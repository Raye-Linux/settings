// SPDX-License-Identifier: GPL-3.0-or-later
#include "systeminfo.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrl>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace {
// switches to the Raye kernel safely (raye-kernel package)
constexpr char kernelSetup[] = "/usr/libexec/raye-kernel-setup";

const QString secureBootVar =
    QStringLiteral("/sys/firmware/efi/efivars/SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c");

QString readAll(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

QString home(const QString &relative)
{
    return QDir::homePath() + QLatin1Char('/') + relative;
}

QString windowsRoot()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/raye/windows");
}

QString mangohudFile()
{
    // read by systemd for the whole session, so every game gets it
    return home(QStringLiteral(".config/environment.d/90-raye-mangohud.conf"));
}
} // namespace

SystemInfo::SystemInfo(QObject *parent)
    : QObject(parent)
{
    refresh();
}

int SystemInfo::parseSecureBoot(const QByteArray &efivar)
{
    // four bytes of attributes, then one byte: 1 when Secure Boot is on
    if (efivar.size() < 5)
        return -1;
    return efivar.at(4) == 1 ? 1 : 0;
}

bool SystemInfo::crypttabHasEntries(const QString &crypttab)
{
    for (const QString &line : crypttab.split(QLatin1Char('\n'))) {
        const QString l = line.trimmed();
        if (!l.isEmpty() && !l.startsWith(QLatin1Char('#')))
            return true;
    }
    return false;
}

QStringList SystemInfo::parseGpus(const QString &lspciMachine)
{
    // lspci -mm: slot "class" "vendor" "device" ...
    QStringList gpus;
    static const QRegularExpression fields(QStringLiteral("\"([^\"]*)\""));
    for (const QString &line : lspciMachine.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        QStringList f;
        for (auto it = fields.globalMatch(line); it.hasNext();)
            f.append(it.next().captured(1));
        if (f.size() >= 3 && (f.at(0).contains(QLatin1String("VGA")) || f.at(0).contains(QLatin1String("3D"))
                              || f.at(0).contains(QLatin1String("Display"))))
            gpus.append(f.at(1) + QLatin1Char(' ') + f.at(2));
    }
    return gpus;
}

void SystemInfo::refresh()
{
    QFile sb(secureBootVar);
    m_secureBoot = QDir(QStringLiteral("/sys/firmware/efi")).exists()
        ? (sb.open(QIODevice::ReadOnly) ? parseSecureBoot(sb.readAll()) : 0)
        : -1;
    m_tpm = QFile::exists(QStringLiteral("/dev/tpmrm0")) || QFile::exists(QStringLiteral("/sys/class/tpm/tpm0"));
    m_encrypted = crypttabHasEntries(readAll(QStringLiteral("/etc/crypttab")));
    m_driversDone = readAll(QStringLiteral("/var/lib/raye/drivers-done")).trimmed();
    m_gamemode = !QStandardPaths::findExecutable(QStringLiteral("gamemoderun")).isEmpty();

    QString status;
    m_rayeKeyStatus.clear();
    if (QFile::exists(QString::fromLatin1(kernelSetup))) {
        QProcess setup;
        setup.start(QString::fromLatin1(kernelSetup), {QStringLiteral("status")});
        if (setup.waitForFinished(5000))
            status = QString::fromUtf8(setup.readAllStandardOutput());
        if (m_secureBoot == 0 && setup.state() == QProcess::NotRunning) {
            setup.start(QString::fromLatin1(kernelSetup), {QStringLiteral("status"), QStringLiteral("key")});
            if (setup.waitForFinished(5000) && setup.exitStatus() == QProcess::NormalExit && setup.exitCode() == 0)
                m_rayeKeyStatus = QString::fromUtf8(setup.readAllStandardOutput()).trimmed();
        }
    }
    m_rayeKernel = kernelState(readAll(QStringLiteral("/proc/sys/kernel/osrelease")).trimmed(), status);

    QProcess lspci;
    lspci.start(QStringLiteral("lspci"), {QStringLiteral("-mm")});
    lspci.waitForFinished(5000);
    m_gpus = parseGpus(QString::fromUtf8(lspci.readAllStandardOutput()));
    loadWindowsSpaces();
    Q_EMIT changed();
}

bool SystemInfo::recoveryKeyFile() const
{
    return QFile::exists(home(QStringLiteral(".local/share/raye/recovery-key")));
}

bool SystemInfo::mangohud() const
{
    return QFile::exists(mangohudFile());
}

void SystemInfo::setMangohud(bool on)
{
    if (on == mangohud())
        return;
    if (on) {
        QDir().mkpath(QFileInfo(mangohudFile()).absolutePath());
        QFile f(mangohudFile());
        if (f.open(QIODevice::WriteOnly))
            f.write("# set by Raye Settings > Gaming: frame rate overlay in every game\nMANGOHUD=1\n");
    } else {
        QFile::remove(mangohudFile());
    }
    Q_EMIT changed();
}

QStringList SystemInfo::windowsApps() const
{
    return QDir(windowsRoot()).entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks, QDir::Name);
}

QVariantList SystemInfo::windowsSpacesFrom(const QStringList &spaces, const QByteArray &listJson)
{
    // no answer from the tool yet: a folder with no program is not empty, only unknown
    const bool answered = QJsonDocument::fromJson(listJson).isArray();
    QHash<QString, QList<QJsonObject>> known;
    for (const QJsonValue &value : QJsonDocument::fromJson(listJson).array()) {
        const QJsonObject program = value.toObject();
        const QString space = program.value(QStringLiteral("space")).toString();
        if (!space.isEmpty() && !program.value(QStringLiteral("name")).toString().isEmpty())
            known[space].append(program);
    }
    QVariantList out;
    for (const QString &space : spaces) {
        const auto programs = known.value(space);
        const bool shared = space == QLatin1String("default") || programs.size() > 1
            || (!programs.isEmpty() && programs.first().value(QStringLiteral("shared")).toBool());
        const auto row = [&](const QJsonObject &program) {
            const QString name = program.value(QStringLiteral("name")).toString();
            const QString icon = program.value(QStringLiteral("icon")).toString();
            const QString key = program.value(QStringLiteral("key")).toString();
            return QVariantMap{
                {QStringLiteral("space"), space},
                {QStringLiteral("name"), name.isEmpty() ? space : name},
                {QStringLiteral("size"), program.value(QStringLiteral("size")).toInteger(-1)},
                {QStringLiteral("iconSource"), QDir::isAbsolutePath(icon) ? QUrl::fromLocalFile(icon) : QUrl()},
                {QStringLiteral("key"), shared ? key : QString()},
                {QStringLiteral("empty"), answered && program.isEmpty()},
                {QStringLiteral("removable"), !shared || (!key.isEmpty() && program.value(QStringLiteral("removable")).toBool(true))}};
        };
        if (programs.isEmpty())
            out << row({});
        else
            for (const QJsonObject &program : programs)
                out << row(program);
    }
    return out;
}

void SystemInfo::loadWindowsSpaces()
{
    // the folders at once, then what the tool knows about them
    m_windowsSpaces = windowsSpacesFrom(windowsApps(), {});
    Q_EMIT changed();
    if (m_windowsLister || m_windowsSpaces.isEmpty())
        return;
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("raye-windows"));
    if (tool.isEmpty())
        return;
    m_windowsLister = new QProcess(this);
    connect(m_windowsLister, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
        QProcess *p = m_windowsLister;
        m_windowsLister = nullptr;
        if (status == QProcess::NormalExit && code == 0) {
            m_windowsSpaces = windowsSpacesFrom(windowsApps(), p->readAllStandardOutput());
            Q_EMIT changed();
        }
        p->deleteLater();
    });
    connect(m_windowsLister, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_windowsLister) {
            m_windowsLister->deleteLater();
            m_windowsLister = nullptr;
        }
    });
    m_windowsLister->start(tool, {QStringLiteral("list"), QStringLiteral("--json")});
}

void SystemInfo::lookForDrivers()
{
    // the boot-time run happens once; this one looks again, and the sudo
    // group may start it without a password
    QProcess::startDetached(QStringLiteral("systemctl"),
                            {QStringLiteral("start"), QStringLiteral("--no-block"), QStringLiteral("raye-drivers-check.service")});
}

void SystemInfo::forgetWindowsApp(const QString &space, const QString &key)
{
    if (m_windowsRemover)
        return;
    auto *process = new QProcess(this);
    m_windowsRemover = process;
    Q_EMIT changed();
    const auto done = [this, process](bool ok) {
        m_windowsRemover = nullptr;
        process->deleteLater();
        if (m_windowsLister) {
            m_windowsLister->disconnect(this);
            m_windowsLister->kill();
            m_windowsLister->deleteLater();
            m_windowsLister = nullptr;
        }
        loadWindowsSpaces();
        Q_EMIT windowsRemovalFinished(ok);
    };
    connect(process, &QProcess::finished, this, [done](int code, QProcess::ExitStatus status) {
        done(code == 0 && status == QProcess::NormalExit);
    });
    connect(process, &QProcess::errorOccurred, this, [done](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            done(false);
    });
    const QStringList args = key.isEmpty()
        ? QStringList{QStringLiteral("remove-space"), space}
        : QStringList{QStringLiteral("uninstall"), space, key};
    process->start(QStringLiteral("raye-windows"), args);
}

QString SystemInfo::kernelState(const QString &uname, const QString &setupStatus)
{
    const QString status = setupStatus.trimmed();
    static const QStringList known = {QStringLiteral("enrolled"), QStringLiteral("pending"),
                                      QStringLiteral("trial"), QStringLiteral("failed"),
                                      QStringLiteral("not-enrolled"), QStringLiteral("no-secure-boot"),
                                      QStringLiteral("nvidia")};
    if (!known.contains(status))
        return QStringLiteral("unavailable");
    if (uname.endsWith(QLatin1String("-raye")))
        return QStringLiteral("running");
    // the states the page shows as they are; the others mean "not in use"
    if (status == QLatin1String("enrolled") || status == QLatin1String("pending")
        || status == QLatin1String("trial") || status == QLatin1String("failed")
        || status == QLatin1String("nvidia"))
        return status;
    return QStringLiteral("off");
}

QStringList SystemInfo::actionsNeeded(int secureBoot, const QString &tpmState, bool recoveryKeyFile, int firewall)
{
    QStringList actions;
    if (secureBoot == 0)
        actions.append(QStringLiteral("secure-boot"));
    if (tpmState == QLatin1String("stale"))
        actions.append(QStringLiteral("tpm"));
    if (recoveryKeyFile)
        actions.append(QStringLiteral("recovery-key"));
    if (firewall != 1)
        actions.append(QStringLiteral("firewall"));
    return actions;
}

QString SystemInfo::enrollmentCode(const QByteArray &output)
{
    static const QRegularExpression digits(QStringLiteral("^[0-9]{6}$"));
    const QString code = QString::fromUtf8(output).trimmed();
    return digits.match(code).hasMatch() ? code : QString();
}

void SystemInfo::enableRayeKernel()
{
    enroll(QStringLiteral("enroll"));
}

void SystemInfo::enrollRayeKey()
{
    if (m_secureBoot == 0 && m_rayeKeyStatus != QLatin1String("enrolled"))
        enroll(QStringLiteral("enroll-key"));
}

void SystemInfo::enroll(const QString &command)
{
    if (m_kernelBusy)
        return;
    m_kernelBusy = true;
    m_enrollCode.clear();
    Q_EMIT changed();
    // asks for the password: this changes what the computer starts
    auto *setup = new QProcess(this);
    const auto finished = [this, setup](int code, QProcess::ExitStatus status) {
        if (status == QProcess::NormalExit && code == 0)
            m_enrollCode = enrollmentCode(setup->readAllStandardOutput());
        m_kernelBusy = false;
        setup->deleteLater();
        refresh();
    };
    connect(setup, &QProcess::finished, this, finished);
    connect(setup, &QProcess::errorOccurred, this, [finished](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart)
            finished(-1, QProcess::CrashExit);
    });
    setup->start(QStringLiteral("pkexec"), {QString::fromLatin1(kernelSetup), command});
}

void SystemInfo::disableRayeKernel()
{
    if (m_kernelBusy)
        return;
    m_kernelBusy = true;
    Q_EMIT changed();
    auto *setup = new QProcess(this);
    connect(setup, &QProcess::finished, this, [this, setup](int, QProcess::ExitStatus) {
        m_kernelBusy = false;
        m_enrollCode.clear();
        setup->deleteLater();
        refresh();
    });
    setup->start(QStringLiteral("pkexec"), {QString::fromLatin1(kernelSetup), QStringLiteral("remove")});
}
