// SPDX-License-Identifier: GPL-3.0-or-later
#include "devtools.h"

#include <KLocalizedString>
#include <PackageKit/Daemon>
#include <PackageKit/Transaction>

#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>

#include <algorithm>
#include <memory>

namespace {
const QString efivarPath = QStringLiteral("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");
constexpr quint64 taintUnsignedModule = 1u << 13;

QString toolName(const QString &id)
{
    if (id == QLatin1String("git"))
        return i18nc("@label a developer tool", "Git");
    if (id == QLatin1String("build-essential"))
        return i18nc("@label a developer tool", "C and C++ build tools");
    if (id == QLatin1String("cmake"))
        return i18nc("@label a developer tool", "CMake");
    if (id == QLatin1String("python"))
        return i18nc("@label a developer tool", "pip for Python");
    return i18nc("@label a developer tool", "Visual Studio Code");
}

QString toolDescription(const QString &id)
{
    if (id == QLatin1String("git"))
        return i18nc("@info", "Keep track of changes to your code and work with GitHub");
    if (id == QLatin1String("build-essential"))
        return i18nc("@info", "gcc, g++ and make, to build programs from their source code");
    if (id == QLatin1String("cmake"))
        return i18nc("@info", "Build projects that come with a CMakeLists.txt file");
    if (id == QLatin1String("python"))
        return i18nc("@info", "Install Python packages for your projects");
    return i18nc("@info", "A code editor. Opens its page in the Store.");
}
} // namespace

DevTools::DevTools(QObject *parent)
    : QObject(parent)
    , m_efivar(efivarPath)
{
}

const QList<DevTools::Tool> &DevTools::catalogue()
{
    static const QList<Tool> list{
        {QStringLiteral("git"), QStringLiteral("git"), {}, {QStringLiteral("/usr/bin/git")}},
        {QStringLiteral("build-essential"), QStringLiteral("build-essential"), {},
         {QStringLiteral("/usr/bin/make"), QStringLiteral("/usr/bin/g++")}},
        {QStringLiteral("cmake"), QStringLiteral("cmake"), {}, {QStringLiteral("/usr/bin/cmake")}},
        {QStringLiteral("python"), QStringLiteral("python3-pip"), {}, {QStringLiteral("/usr/bin/pip3")}},
        {QStringLiteral("vscode"), {}, QStringLiteral("com.visualstudio.code"), {QStringLiteral("/usr/bin/code")}},
    };
    return list;
}

bool DevTools::installed(const Tool &tool) const
{
    for (const QString &path : tool.needs) {
        if (!QFileInfo::exists(m_root + path))
            return false;
    }
    return true;
}

QVariantList DevTools::tools() const
{
    QVariantList out;
    for (const Tool &tool : catalogue()) {
        out.append(QVariantMap{{QStringLiteral("id"), tool.id},
                               {QStringLiteral("name"), toolName(tool.id)},
                               {QStringLiteral("description"), toolDescription(tool.id)},
                               {QStringLiteral("installed"), installed(tool)},
                               {QStringLiteral("store"), !tool.storeId.isEmpty()}});
    }
    return out;
}

bool DevTools::logViewerInstalled() const
{
    return QFileInfo::exists(m_root + QStringLiteral("/usr/bin/ksystemlog"));
}

bool DevTools::rayeKeyEnrolled() const
{
    return std::any_of(m_mokKeys.cbegin(), m_mokKeys.cend(), [](const QString &k) { return isRayeKey(k); });
}

QStringList DevTools::parseMokSubjects(const QString &out)
{
    static const QRegularExpression subject(QStringLiteral("^\\s*Subject:(.*)$"), QRegularExpression::MultilineOption);
    static const QRegularExpression cn(QStringLiteral("(?:^|,)\\s*CN\\s*=\\s*([^,]+)"));
    QStringList keys;
    auto it = subject.globalMatch(out);
    while (it.hasNext()) {
        const QString line = it.next().captured(1);
        const auto m = cn.match(line);
        const QString name = (m.hasMatch() ? m.captured(1) : line).trimmed();
        if (!name.isEmpty())
            keys.append(name);
    }
    return keys;
}

bool DevTools::isRayeKey(const QString &name)
{
    return name.startsWith(QLatin1String("Raye Linux"));
}

bool DevTools::hasUnsignedModules(const QByteArray &tainted)
{
    bool ok = false;
    const quint64 flags = tainted.trimmed().toULongLong(&ok);
    return ok && (flags & taintUnsignedModule);
}

void DevTools::refresh()
{
    QFile sb(m_efivar);
    if (!sb.open(QIODevice::ReadOnly)) {
        m_secureBoot = -1;
    } else {
        // four bytes of attributes, then one byte: 1 when Secure Boot is on
        const QByteArray data = sb.readAll();
        m_secureBoot = data.size() < 5 ? -1 : (data.at(4) == 1 ? 1 : 0);
    }
    QFile tainted(m_tainted);
    m_unsigned = tainted.open(QIODevice::ReadOnly) && hasUnsignedModules(tainted.readAll());
    Q_EMIT changed();

    if (m_mokutil.isEmpty())
        return;
    auto *process = new QProcess(this);
    process->setProgram(m_mokutil.first());
    process->setArguments(m_mokutil.mid(1) + QStringList{QStringLiteral("--list-enrolled")});
    connect(process, &QProcess::finished, this, [this, process](int, QProcess::ExitStatus status) {
        process->deleteLater();
        const QString out = QString::fromUtf8(process->readAllStandardOutput());
        // an empty list ends with code 1 and says so; that is an answer too
        m_mokRead = status == QProcess::NormalExit
                    && (process->exitCode() == 0 || out.contains(QLatin1String("is empty")));
        m_mokKeys = m_mokRead ? parseMokSubjects(out) : QStringList();
        Q_EMIT changed();
    });
    connect(process, &QProcess::errorOccurred, this, [this, process](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart)
            return;
        process->deleteLater();
        m_mokRead = false;
        m_mokKeys.clear();
        Q_EMIT changed();
    });
    process->start();
}

void DevTools::launch(const QStringList &args)
{
    const QStringList command = m_launch + args;
    QProcess::startDetached(command.first(), command.mid(1));
}

void DevTools::install(const QString &id)
{
    if (!m_busyId.isEmpty())
        return;
    for (const Tool &tool : catalogue()) {
        if (tool.id != id)
            continue;
        if (!tool.storeId.isEmpty()) {
            launch({QStringLiteral("raye-store"), QStringLiteral("--open"), tool.storeId});
            return;
        }
        if (!installed(tool))
            installPackage(tool.id, tool.package);
        return;
    }
}

void DevTools::openLogs()
{
    if (logViewerInstalled()) {
        launch({QStringLiteral("ksystemlog")});
        return;
    }
    installPackage(QStringLiteral("logs"), QStringLiteral("ksystemlog"), [this] {
        if (logViewerInstalled())
            launch({QStringLiteral("ksystemlog")});
    });
}

void DevTools::installPackage(const QString &id, const QString &package, std::function<void()> then)
{
    if (!m_busyId.isEmpty())
        return;
    m_busyId = id;
    m_percent = -1;
    m_error.clear();
    Q_EMIT changed();
    auto packageId = std::make_shared<QString>();
    auto fail = [this] {
        m_busyId.clear();
        m_percent = -1;
        m_error = i18nc("@info", "It couldn't be installed. Check your connection and try again.");
        Q_EMIT changed();
    };
    PackageKit::Transaction *resolve = PackageKit::Daemon::resolve(package, PackageKit::Transaction::FilterNotInstalled);
    connect(resolve, &PackageKit::Transaction::package, this,
            [packageId](PackageKit::Transaction::Info, const QString &pid, const QString &) { *packageId = pid; });
    connect(resolve, &PackageKit::Transaction::finished, this, [this, packageId, fail, then](PackageKit::Transaction::Exit) {
        if (packageId->isEmpty()) {
            fail();
            return;
        }
        PackageKit::Transaction *t = PackageKit::Daemon::installPackage(*packageId);
        connect(t, &PackageKit::Transaction::percentageChanged, this, [this, t] {
            const uint p = t->percentage();
            m_percent = p <= 100 ? int(p) : -1;
            Q_EMIT changed();
        });
        connect(t, &PackageKit::Transaction::finished, this, [this, fail, then](PackageKit::Transaction::Exit exit) {
            if (exit != PackageKit::Transaction::ExitSuccess && exit != PackageKit::Transaction::ExitCancelled) {
                fail();
                return;
            }
            m_busyId.clear();
            m_percent = -1;
            Q_EMIT changed();
            if (exit == PackageKit::Transaction::ExitSuccess && then)
                then();
        });
    });
}
