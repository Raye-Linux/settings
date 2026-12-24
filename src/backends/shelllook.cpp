// SPDX-License-Identifier: GPL-3.0-or-later
#include "shelllook.h"

#include <KConfigGroup>
#include <QDebug>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

namespace {
const QString appearanceGroup = QStringLiteral("Appearance");
const QString lookWindows11 = QStringLiteral("windows11");
const QString lookWindows10 = QStringLiteral("windows10");
const QString lookWindows7 = QStringLiteral("windows7");
const QString lookRetro = QStringLiteral("retro");

// the word a value stands for, or "" for one the shell does not know
QString word(const QString &value)
{
    const QString v = value.trimmed().toLower();
    if (v == lookWindows10 || v == QLatin1String("10") || v == QLatin1String("win10"))
        return lookWindows10;
    if (v == lookWindows7 || v == QLatin1String("7") || v == QLatin1String("win7"))
        return lookWindows7;
    if (v == lookRetro)
        return lookRetro;
    if (v == lookWindows11 || v == QLatin1String("11") || v == QLatin1String("win11"))
        return lookWindows11;
    return QString();
}

// what the theme says of a look; empty when it has no file
QJsonObject readFile(const QString &id)
{
    QFile file(QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("raye/looks/%1/look.json").arg(id)));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly))
        return {};
    QJsonParseError error;
    const QJsonObject data = QJsonDocument::fromJson(file.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError)
        qWarning() << file.fileName() << "is not a look:" << error.errorString();
    return data;
}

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
    const QString w = word(value);
    return w.isEmpty() ? lookWindows11 : w;
}

bool ShellLook::isWindows10(const KSharedConfigPtr &shellrc)
{
    return readLook(shellrc) == lookWindows10;
}

bool ShellLook::isWindows7(const KSharedConfigPtr &shellrc)
{
    return readLook(shellrc) == lookWindows7;
}

bool ShellLook::isRetro(const KSharedConfigPtr &shellrc)
{
    return readLook(shellrc) == lookRetro;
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

    const QJsonObject data = readFile(id);
    QVariantMap found = data.value(QLatin1String("values")).toObject().toVariantMap();
    found.insert(data.value(mode).toObject().toVariantMap());
    m_values.insert(key, found);
    return found;
}

QUrl ShellLook::wallpaper(const QString &look, bool night)
{
    QString name = readFile(normalize(look)).value(QLatin1String("wallpaper")).toString();
    if (name.isEmpty() || name.contains(QLatin1Char('/')))
        name = night ? QStringLiteral("Raye") : QStringLiteral("Raye-Lumen");
    const QString folder = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("wallpapers/") + name, QStandardPaths::LocateDirectory);
    return folder.isEmpty() ? QUrl() : QUrl::fromLocalFile(folder);
}

void ShellLook::setLook(const QString &look)
{
    const QString value = word(look);
    if (value.isEmpty())
        return;
    if (value == this->look() && m_config->group(appearanceGroup).hasKey("Look"))
        return;
    KConfigGroup g = m_config->group(appearanceGroup);
    g.writeEntry("Look", value, KConfig::Notify);
    m_config->sync();
    Q_EMIT changed();
}
