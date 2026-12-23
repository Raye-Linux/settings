// SPDX-License-Identifier: GPL-3.0-or-later
#include "drivers.h"

#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>

#include <PackageKit/Daemon>
#include <PackageKit/Transaction>

#include <algorithm>
#include <memory>

namespace {
// a driver whose modules are built on the machine
bool buildsModules(const QString &package)
{
    static const QRegularExpression dkms(QStringLiteral("^(nvidia-driver-|bcmwl-)|-dkms$"));
    return dkms.match(package).hasMatch();
}

bool isNvidia(const QString &package)
{
    return package.startsWith(QLatin1String("nvidia-driver-"));
}

// "nvidia-driver-595-open" -> "595"; "" for a data-centre build or a
// package that is not an NVIDIA driver
QString nvidiaBranch(const QString &package)
{
    static const QRegularExpression branch(QStringLiteral("^nvidia-driver-(\\d+)(-open)?$"));
    const QRegularExpressionMatch m = branch.match(package);
    return m.hasMatch() ? m.captured(1) : QString();
}

QProcess *start(QObject *parent, const QString &program, const QStringList &arguments)
{
    auto *p = new QProcess(parent);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    p->setProcessEnvironment(env);
    p->setProcessChannelMode(QProcess::SeparateChannels);
    p->start(program, arguments);
    return p;
}
} // namespace

DriverUpdates::DriverUpdates(QObject *parent)
    : QAbstractListModel(parent)
{
    refresh();
}

bool DriverUpdates::supported() const
{
    return !QStandardPaths::findExecutable(QStringLiteral("ubuntu-drivers")).isEmpty();
}

QList<DriverEntry> DriverUpdates::parseDevices(const QString &output)
{
    QList<DriverEntry> entries;
    QString vendor;
    QString model;
    bool openOnly = false;
    bool inDevice = false;
    static const QRegularExpression field(QStringLiteral("^(\\w+)\\s*:\\s*(.*)$"));
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1String("== "))) {
            inDevice = true;
            vendor.clear();
            model.clear();
            openOnly = false;
            continue;
        }
        const QRegularExpressionMatch m = field.match(line);
        if (!inDevice || !m.hasMatch())
            continue;
        const QString key = m.captured(1);
        const QString value = m.captured(2).trimmed();
        if (key == QLatin1String("modalias")) {
            // the same cards as open_only_cards() in raye-drivers
            static const QRegularExpression card(
                QStringLiteral("^pci:v000010DEd0000(2342|2348|2[9A-F][0-9A-F]{2}|[3-9A-F][0-9A-F]{3})sv"),
                QRegularExpression::CaseInsensitiveOption);
            openOnly = card.match(value).hasMatch();
        } else if (key == QLatin1String("vendor")) {
            vendor = value;
        } else if (key == QLatin1String("model")) {
            model = value;
        } else if (key == QLatin1String("driver")) {
            // "nvidia-driver-580-open - distro non-free recommended"
            const QString package = value.section(QLatin1Char(' '), 0, 0);
            const QStringList words = value.section(QLatin1String(" - "), 1).split(QLatin1Char(' '), Qt::SkipEmptyParts);
            if (package.isEmpty() || package.startsWith(QLatin1String("oem-")))
                continue;
            DriverEntry entry;
            entry.device = model.isEmpty() ? vendor : vendor.isEmpty() ? model : vendor + QStringLiteral(" · ") + model;
            entry.package = package;
            entry.openOnly = openOnly;
            entry.recommended = words.contains(QLatin1String("recommended"));
            entry.free = words.contains(QLatin1String("free"));
            entry.builtin = words.contains(QLatin1String("builtin"));
            entries << entry;
        }
    }
    return entries;
}

QHash<QString, QString> DriverUpdates::parseModules(const QString &output)
{
    QHash<QString, QString> modules;
    static const QRegularExpression line(QStringLiteral("^(\\S+), \\(kernel modules provided by (\\S+)\\)$"));
    const QStringList lines = output.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QRegularExpressionMatch m = line.match(raw.trimmed());
        if (m.hasMatch())
            modules.insert(m.captured(1), m.captured(2));
    }
    return modules;
}

QStringList DriverUpdates::parseInstalled(const QString &output)
{
    QStringList names;
    const QStringList lines = output.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        const QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        // "ii": installed; "rc" is only its configuration left behind
        if (parts.size() >= 2 && parts.at(1).startsWith(QLatin1String("ii")))
            names << parts.at(0).section(QLatin1Char(':'), 0, 0);
    }
    return names;
}

QString DriverUpdates::stateOf(const DriverEntry &entry)
{
    if (entry.installed)
        return QStringLiteral("installed");
    if (entry.legacyNvidia)
        return QStringLiteral("legacy");
    if (entry.builtin)
        return QStringLiteral("builtin");
    if (entry.rayeKernel)
        return QStringLiteral("kernel");
    if (entry.otherInstalled)
        return QStringLiteral("other");
    if (entry.modules.isEmpty() && buildsModules(entry.package))
        return QStringLiteral("unsigned");
    return QStringLiteral("installable");
}

QStringList DriverUpdates::packagesOf(const DriverEntry &entry)
{
    QStringList packages{entry.package};
    if (!entry.modules.isEmpty())
        packages << entry.modules;
    // Recommends of the driver, which raye-drivers gets through apt: the
    // NVIDIA Control Panel in Start, and graphics switching (PRIME) on a
    // laptop with two graphics chips
    if (isNvidia(entry.package))
        packages << QStringLiteral("nvidia-settings") << QStringLiteral("nvidia-prime");
    return packages;
}

QStringList DriverUpdates::parseNvidiaLspci(const QString &output)
{
    QStringList gpus;
    // e.g. "01:00.0 VGA compatible controller [0300]: NVIDIA Corporation GK208B [GeForce GT 730] [10de:1287] (rev a1)"
    static const QRegularExpression lineRe(QStringLiteral(":\\s+(NVIDIA Corporation[^\\n]*)"));
    for (const QString &raw : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        if (!raw.contains(QLatin1String("VGA"), Qt::CaseInsensitive)
            && !raw.contains(QLatin1String("3D controller"), Qt::CaseInsensitive)
            && !raw.contains(QLatin1String("[0300]"))
            && !raw.contains(QLatin1String("[0302]")))
            continue;
        const QRegularExpressionMatch m = lineRe.match(raw);
        if (m.hasMatch()) {
            QString name = m.captured(1).trimmed();
            // strip trailing PCI ID / rev suffixes like "[10de:1287] (rev a1)"
            name.remove(QRegularExpression(QStringLiteral("\\s*\\(rev [^)]+\\)\\s*$")));
            name.remove(QRegularExpression(QStringLiteral("\\s*\\[[0-9a-fA-F]{4}:[0-9a-fA-F]{4}\\]\\s*$")));
            if (!name.isEmpty() && !gpus.contains(name))
                gpus << name;
        }
    }
    return gpus;
}

QList<DriverEntry> DriverUpdates::offered(const QList<DriverEntry> &all, const QStringList &installed, const QString &kernel,
                                          const QStringList &available, const QStringList &nvidiaGpus)
{
    const bool rayeKernel = kernel.endsWith(QLatin1String("-raye"));
    // the NVIDIA branch to show for each device: the recommended one, or
    // the newest when ubuntu-drivers recommends none
    const auto cannotRun = [](const DriverEntry &e) {
        return e.openOnly && isNvidia(e.package) && !e.package.endsWith(QLatin1String("-open"));
    };
    QHash<QString, QString> recommended;
    QHash<QString, int> newest;
    bool nvidiaIn = false;
    bool hasProprietaryNvidia = false;
    for (const DriverEntry &e : all) {
        const QString b = nvidiaBranch(e.package);
        if (!b.isEmpty()) {
            hasProprietaryNvidia = true;
            if (e.recommended && !cannotRun(e))
                recommended.insert(e.device, b);
            if (!cannotRun(e))
                newest.insert(e.device, std::max(newest.value(e.device), b.toInt()));
        }
        if (isNvidia(e.package) && installed.contains(e.package))
            nvidiaIn = true;
    }

    QList<DriverEntry> out;
    for (DriverEntry e : all) {
        e.installed = installed.contains(e.package);
        if (isNvidia(e.package) && !e.installed) {
            if (cannotRun(e))
                continue;
            const QString branch = nvidiaBranch(e.package);
            const QString wanted = recommended.contains(e.device) ? recommended.value(e.device)
                                                                  : QString::number(newest.value(e.device));
            if (branch.isEmpty() || branch != wanted)
                continue;
            e.otherInstalled = nvidiaIn;
            // on the Raye kernel the driver comes with the modules Raye signed
            // for it, as raye-drivers installs it, when the repository has them
            const QString raye = QStringLiteral("linux-modules-nvidia-%1%2-raye")
                                     .arg(branch, e.package.endsWith(QLatin1String("-open")) ? QStringLiteral("-open") : QString());
            if (rayeKernel && available.contains(raye))
                e.modules = raye;
            else
                e.rayeKernel = rayeKernel;
        }
        out << e;
    }
    if (!hasProprietaryNvidia && !nvidiaIn && !nvidiaGpus.isEmpty()) {
        for (const QString &gpu : nvidiaGpus) {
            DriverEntry legacy;
            legacy.device = gpu;
            legacy.package = QStringLiteral("nouveau");
            legacy.free = true;
            legacy.builtin = true;
            legacy.legacyNvidia = true;
            out << legacy;
        }
    }
    return out;
}

int DriverUpdates::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_entries.size();
}

QVariant DriverUpdates::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_entries.size())
        return {};
    const DriverEntry &e = m_entries.at(index.row());
    switch (role) {
    case DeviceRole:
        return e.device;
    case Qt::DisplayRole:
    case PackageRole:
        return e.package;
    case RecommendedRole:
        return e.recommended;
    case InstalledRole:
        return e.installed;
    case BuiltinRole:
        return e.builtin;
    case StateRole:
        return stateOf(e);
    }
    return {};
}

QHash<int, QByteArray> DriverUpdates::roleNames() const
{
    return {{DeviceRole, "device"},       {PackageRole, "package"}, {RecommendedRole, "recommended"},
            {InstalledRole, "installed"}, {BuiltinRole, "builtin"}, {StateRole, "state"}};
}

void DriverUpdates::refresh()
{
    if (m_checking || !m_busyPackage.isEmpty() || !supported())
        return;
    m_checking = true;
    Q_EMIT checkingChanged();
    // ubuntu-drivers reads the apt cache: a few seconds, so out of the UI
    // thread, and the two lists one after the other
    QProcess *devices = start(this, QStringLiteral("ubuntu-drivers"), {QStringLiteral("devices")});
    m_process = devices;
    connect(devices, &QProcess::finished, this, [this, devices] {
        const QString devicesOut = QString::fromUtf8(devices->readAllStandardOutput());
        devices->deleteLater();
        QProcess *list = start(this, QStringLiteral("ubuntu-drivers"), {QStringLiteral("list")});
        m_process = list;
        connect(list, &QProcess::finished, this, [this, list, devicesOut] {
            listed(devicesOut, QString::fromUtf8(list->readAllStandardOutput()));
            list->deleteLater();
        });
        connect(list, &QProcess::errorOccurred, this, [this, list, devicesOut](QProcess::ProcessError error) {
            if (error == QProcess::FailedToStart) {
                listed(devicesOut, QString());
                list->deleteLater();
            }
        });
    });
    connect(devices, &QProcess::errorOccurred, this, [this, devices](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            listed(QString(), QString());
            devices->deleteLater();
        }
    });
}

void DriverUpdates::listed(const QString &devices, const QString &modules)
{
    QList<DriverEntry> entries = parseDevices(devices);
    const QHash<QString, QString> signedModules = parseModules(modules);
    for (DriverEntry &e : entries)
        e.modules = signedModules.value(e.package);
    m_all = entries;
    readInstalled();
}

void DriverUpdates::readInstalled()
{
    QStringList names;
    for (const DriverEntry &e : std::as_const(m_all))
        names << e.package;
    if (names.isEmpty()) {
        show({});
        m_checking = false;
        Q_EMIT checkingChanged();
        return;
    }
    QProcess *query = start(this, QStringLiteral("dpkg-query"),
                            QStringList{QStringLiteral("-W"), QStringLiteral("-f"), QStringLiteral("${Package} ${db:Status-Abbrev}\\n")} + names);
    connect(query, &QProcess::finished, this, [this, query] {
        const QStringList installed = parseInstalled(QString::fromUtf8(query->readAllStandardOutput()));
        query->deleteLater();
        QProcess *names = start(this, QStringLiteral("apt-cache"),
                                {QStringLiteral("pkgnames"), QStringLiteral("linux-modules-nvidia-")});
        connect(names, &QProcess::finished, this, [this, names, installed] {
            const QStringList available = QString::fromUtf8(names->readAllStandardOutput()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
            names->deleteLater();
            show(installed, available);
            m_checking = false;
            Q_EMIT checkingChanged();
        });
    });
}

void DriverUpdates::show(const QStringList &installed, const QStringList &available)
{
    QStringList nvidiaGpus;
    if (!QStandardPaths::findExecutable(QStringLiteral("lspci")).isEmpty()) {
        QProcess probe;
        probe.start(QStringLiteral("lspci"), {QStringLiteral("-nn")});
        if (probe.waitForFinished(3000))
            nvidiaGpus = parseNvidiaLspci(QString::fromUtf8(probe.readAllStandardOutput()));
    }
    const int before = m_entries.size();
    beginResetModel();
    m_entries = offered(m_all, installed, QSysInfo::kernelVersion(), available, nvidiaGpus);
    endResetModel();
    if (before != m_entries.size())
        Q_EMIT countChanged();
}

const DriverEntry *DriverUpdates::find(const QString &package) const
{
    for (const DriverEntry &e : m_entries) {
        if (e.package == package)
            return &e;
    }
    return nullptr;
}

bool DriverUpdates::install(const QString &package)
{
    const DriverEntry *e = find(package);
    if (!e || !m_busyPackage.isEmpty() || m_checking || stateOf(*e) != QLatin1String("installable"))
        return false;
    run(*e, true);
    return true;
}

bool DriverUpdates::remove(const QString &package)
{
    const DriverEntry *e = find(package);
    if (!e || !m_busyPackage.isEmpty() || m_checking || !e->installed)
        return false;
    run(*e, false);
    return true;
}

void DriverUpdates::run(const DriverEntry &entry, bool installing)
{
    m_busyPackage = entry.package;
    m_busyRemoving = !installing;
    m_busyPercent = 0;
    Q_EMIT busyChanged();

    // names to package ids first, then the change itself
    auto ids = std::make_shared<QStringList>();
    const auto filter = installing ? PackageKit::Transaction::FilterNotInstalled : PackageKit::Transaction::FilterInstalled;
    PackageKit::Transaction *resolve = PackageKit::Daemon::resolve(packagesOf(entry), filter | PackageKit::Transaction::FilterArch);
    m_transaction = resolve;
    connect(resolve, &PackageKit::Transaction::package, this, [ids](PackageKit::Transaction::Info, const QString &id, const QString &) {
        *ids << id;
    });
    connect(resolve, &PackageKit::Transaction::finished, this, [this, ids, installing](PackageKit::Transaction::Exit exit) {
        if (exit != PackageKit::Transaction::ExitSuccess || ids->isEmpty()) {
            done(false, QString());
            return;
        }
        PackageKit::Transaction *t = installing ? PackageKit::Daemon::installPackages(*ids)
                                                // what only the driver needed goes with it
                                                : PackageKit::Daemon::removePackages(*ids, false, true);
        m_transaction = t;
        auto error = std::make_shared<QString>();
        connect(t, &PackageKit::Transaction::percentageChanged, this, [this, t] {
            const uint p = t->percentage();
            // 101 means "not known"
            if (p <= 100 && int(p) != m_busyPercent) {
                m_busyPercent = int(p);
                Q_EMIT busyChanged();
            }
        });
        connect(t, &PackageKit::Transaction::errorCode, this, [error](PackageKit::Transaction::Error, const QString &details) {
            *error = details;
        });
        connect(t, &PackageKit::Transaction::finished, this, [this, error](PackageKit::Transaction::Exit exit) {
            done(exit == PackageKit::Transaction::ExitSuccess, *error);
        });
    });
}

void DriverUpdates::done(bool ok, const QString &message)
{
    const QString package = m_busyPackage;
    const bool removed = m_busyRemoving;
    m_busyPackage.clear();
    m_busyRemoving = false;
    m_busyPercent = 0;
    Q_EMIT busyChanged();
    Q_EMIT finished(package, removed, ok, message);
    refresh();
}
