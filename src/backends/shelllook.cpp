// SPDX-License-Identifier: GPL-3.0-or-later
#include "shelllook.h"

#include "lookfile.h"

#include <KConfigGroup>
#include <QDir>
#include <QFileInfo>
#include <QSet>
#include <QStandardPaths>

namespace {
const QString appearanceGroup = QStringLiteral("Appearance");
const QString lookWindows11 = QStringLiteral("windows11");

QString readLook(const KSharedConfigPtr &config)
{
    return ShellLook::normalize(config->group(appearanceGroup).readEntry("Look", lookWindows11));
}
}

ShellLook::ShellLook(QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(QStringLiteral("rayeshellrc")))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &g) {
        if (g.name() == appearanceGroup)
            Q_EMIT changed();
    });
}

// the same table as the shell's (ShellSettings, [Appearance] Look)
QString ShellLook::normalize(const QString &value)
{
    return RayeLook::normalize(value);
}

QString ShellLook::base(const QString &look)
{
    return RayeLook::base(look);
}

QVariantList ShellLook::others()
{
    QVariantList found;
    QSet<QString> seen;
    const QStringList folders = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, QStringLiteral("raye/looks"), QStandardPaths::LocateDirectory);
    for (const QString &folder : folders) {
        const QStringList ids = QDir(folder).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name);
        for (const QString &id : ids) {
            const QString name = RayeLook::builtIn(id) || RayeLook::path(id).isEmpty() ? QString() : RayeLook::own(id).value(QLatin1String("name")).toString();
            if (name.isEmpty() || seen.contains(id))
                continue;
            seen.insert(id);
            found << QVariantMap{{QStringLiteral("text"), name}, {QStringLiteral("value"), id}};
        }
    }
    return found;
}

bool ShellLook::isWindows10(const KSharedConfigPtr &shellrc)
{
    return base(readLook(shellrc)) == QLatin1String("windows10");
}

bool ShellLook::isWindows7(const KSharedConfigPtr &shellrc)
{
    return base(readLook(shellrc)) == QLatin1String("windows7");
}

bool ShellLook::isRetro(const KSharedConfigPtr &shellrc)
{
    return base(readLook(shellrc)) == QLatin1String("retro");
}

QString ShellLook::look() const
{
    return readLook(m_config);
}

bool ShellLook::accentChosen() const
{
    return m_config->group(appearanceGroup).readEntry("AccentChosen", false);
}

QVariantMap ShellLook::values(const QString &look, bool night)
{
    const QString id = normalize(look);
    if (id == lookWindows11)
        return {};
    const QString mode = night ? QStringLiteral("night") : QStringLiteral("day");
    const QString key = id + QLatin1Char('/') + mode;
    if (const auto known = m_values.constFind(key); known != m_values.constEnd())
        return *known;

    const QJsonObject data = RayeLook::read(id);
    QVariantMap found = data.value(QLatin1String("values")).toObject().toVariantMap();
    found.insert(data.value(mode).toObject().toVariantMap());
    if (!data.isEmpty()) // else the file could not be read, or not yet
        m_values.insert(key, found);
    return found;
}

QUrl ShellLook::wallpaper(const QString &look, bool night)
{
    QString name = RayeLook::read(normalize(look)).value(QLatin1String("wallpaper")).toString();
    if (name.isEmpty() || name.contains(QLatin1Char('/')))
        name = night ? QStringLiteral("Raye") : QStringLiteral("Raye-Lumen");
    const QString folder = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("wallpapers/") + name, QStandardPaths::LocateDirectory);
    return folder.isEmpty() ? QUrl() : QUrl::fromLocalFile(folder);
}

QUrl ShellLook::picture(const QString &look, bool night)
{
    const QString id = normalize(look);
    const bool own = !RayeLook::read(id).value(QLatin1String("wallpaper")).toString().isEmpty();
    const QString folder = own || !RayeLook::builtIn(id) ? wallpaper(id, night).toLocalFile() : QString();
    if (folder.isEmpty())
        return {};
    for (const QString &images : night ? QStringList{QStringLiteral("images_dark"), QStringLiteral("images")} : QStringList{QStringLiteral("images")}) {
        const QString file = folder + QLatin1String("/contents/") + images + QLatin1String("/1920x1080.jpg");
        if (QFileInfo::exists(file))
            return QUrl::fromLocalFile(file);
    }
    return {};
}

void ShellLook::setLook(const QString &look)
{
    const QString value = normalize(look);
    // a word nobody knows is not the default look
    static const QStringList plain{lookWindows11, QStringLiteral("11"), QStringLiteral("win11")};
    if (value == lookWindows11 && !plain.contains(look.trimmed().toLower()))
        return;
    if (value == this->look() && m_config->group(appearanceGroup).hasKey("Look"))
        return;
    KConfigGroup g = m_config->group(appearanceGroup);
    g.writeEntry("Look", value, KConfig::Notify);
    m_config->sync();
    Q_EMIT changed();
}
