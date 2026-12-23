// SPDX-License-Identifier: GPL-3.0-or-later
#include "startsettings.h"

#include <KConfigGroup>
#include <QDirIterator>
#include <QFile>

namespace {
const QStringList layouts = {QStringLiteral("default"), QStringLiteral("pins"), QStringLiteral("recommendations")};
const QStringList styles = {QStringLiteral("auto"), QStringLiteral("grid"), QStringLiteral("tiles"), QStringLiteral("columns")};
const QStringList sizes = {QStringLiteral("small"), QStringLiteral("normal"), QStringLiteral("large")};
const QStringList allSections = {QStringLiteral("pinned"), QStringLiteral("recommended")};
const QString installedMenu = QStringLiteral("/usr/share/plasma/plasmoids/org.raye.start/contents/ui");
}

StartSettings::StartSettings(QObject *parent)
    : StartSettings(installedMenu, parent)
{
}

StartSettings::StartSettings(const QString &menuFolder, QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(QStringLiteral("rayeshellrc")))
    , m_read(namedIn(menuFolder, {QStringLiteral("startRecentApps"), QStringLiteral("startMostUsed"),
                                  QStringLiteral("startFolders"), QStringLiteral("startIconSize"), QStringLiteral("startSections")}))
    , m_look(m_read.contains(QLatin1String("startSections")))
{
    m_watcher = KConfigWatcher::create(m_config);
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this] {
        Q_EMIT changed();
    });
}

QStringList StartSettings::folderIds()
{
    return {QStringLiteral("settings"), QStringLiteral("files"), QStringLiteral("documents"),
            QStringLiteral("downloads"), QStringLiteral("music"), QStringLiteral("pictures"),
            QStringLiteral("videos"), QStringLiteral("network"), QStringLiteral("personal")};
}

QStringList StartSettings::namedIn(const QString &folder, const QStringList &names)
{
    QStringList found;
    QDirIterator it(folder, {QStringLiteral("*.qml"), QStringLiteral("*.js")}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext() && found.size() < names.size()) {
        QFile file(it.next());
        if (!file.open(QIODevice::ReadOnly))
            continue;
        const QByteArray text = file.readAll();
        for (const QString &name : names) {
            if (!found.contains(name) && text.contains(name.toLatin1()))
                found.append(name);
        }
    }
    return found;
}

QString StartSettings::layout() const
{
    const QString value = m_config->group(QStringLiteral("Start")).readEntry("Layout", QStringLiteral("default")).toLower();
    // the words an older Settings wrote; the shell takes them too
    if (value == QLatin1String("morepins"))
        return QStringLiteral("pins");
    if (value == QLatin1String("morerecommended"))
        return QStringLiteral("recommendations");
    return layouts.contains(value) ? value : QStringLiteral("default");
}

void StartSettings::setLayout(const QString &layout)
{
    if (layouts.contains(layout) && layout != this->layout())
        write("Layout", layout);
}

QString StartSettings::iconSize() const
{
    const QString value = m_config->group(QStringLiteral("Start")).readEntry("IconSize", QString()).trimmed().toLower();
    return value == QLatin1String("large") ? QStringLiteral("large") : QStringLiteral("normal");
}

void StartSettings::setIconSize(const QString &size)
{
    if ((size == QLatin1String("normal") || size == QLatin1String("large")) && size != iconSize())
        write("IconSize", size);
}

bool StartSettings::readBool(const char *key, bool fallback) const
{
    return m_config->group(QStringLiteral("Start")).readEntry(key, fallback);
}

void StartSettings::write(const char *key, const QVariant &value)
{
    KConfigGroup group = m_config->group(QStringLiteral("Start"));
    group.writeEntry(key, value, KConfig::Notify);
    m_config->sync();
    Q_EMIT changed();
}

QString StartSettings::choice(const char *key, const QStringList &known, const QString &fallback) const
{
    const QString value = m_config->group(QStringLiteral("Start")).readEntry(key, fallback).trimmed().toLower();
    return known.contains(value) ? value : fallback;
}

QString StartSettings::style() const { return choice("Style", styles, QStringLiteral("auto")); }
void StartSettings::setStyle(const QString &style)
{
    if (styles.contains(style) && style != this->style())
        write("Style", style);
}

QString StartSettings::size() const { return choice("Size", sizes, QStringLiteral("normal")); }
void StartSettings::setSize(const QString &size)
{
    if (sizes.contains(size) && size != this->size())
        write("Size", size);
}

QStringList StartSettings::sections() const
{
    QStringList known;
    const QStringList stored = m_config->group(QStringLiteral("Start")).readEntry("Sections", allSections);
    for (const QString &id : stored) {
        if (allSections.contains(id) && !known.contains(id))
            known.append(id);
    }
    return known;
}

void StartSettings::setSections(const QStringList &sections)
{
    QStringList next;
    for (const QString &id : sections) {
        if (allSections.contains(id) && !next.contains(id))
            next.append(id);
    }
    if (next != this->sections())
        write("Sections", next);
}

void StartSettings::showSection(const QString &id, bool on)
{
    QStringList next = sections();
    next.removeAll(id);
    if (on && id == QLatin1String("pinned"))
        next.prepend(id);
    else if (on)
        next.append(id);
    if (on != sections().contains(id))
        setSections(next);
}

bool StartSettings::recommended() const { return readBool("Recommended", true); }
void StartSettings::setRecommended(bool on) { if (on != recommended()) write("Recommended", on); }
bool StartSettings::recentApps() const { return readBool("RecentApps", true); }
void StartSettings::setRecentApps(bool on) { if (on != recentApps()) write("RecentApps", on); }
bool StartSettings::mostUsed() const { return readBool("MostUsed", false); }
void StartSettings::setMostUsed(bool on) { if (on != mostUsed()) write("MostUsed", on); }

bool StartSettings::addNewApps() const
{
    return m_config->group(QStringLiteral("Desktop")).readEntry("AddNewApps", true);
}

void StartSettings::setAddNewApps(bool on)
{
    if (on == addNewApps())
        return;
    m_config->group(QStringLiteral("Desktop")).writeEntry("AddNewApps", on, KConfig::Notify);
    m_config->sync();
    Q_EMIT changed();
}

QStringList StartSettings::folders() const
{
    const QStringList stored = m_config->group(QStringLiteral("Start"))
                                   .readEntry("Folders", QStringList{QStringLiteral("settings"), QStringLiteral("files")});
    QStringList known;
    for (const QString &id : folderIds()) {
        if (stored.contains(id))
            known.append(id);
    }
    return known;
}

void StartSettings::setFolder(const QString &id, bool on)
{
    if (!folderIds().contains(id) || folders().contains(id) == on)
        return;
    QStringList next;
    const QStringList current = folders();
    for (const QString &known : folderIds()) {
        if (known == id ? on : current.contains(known))
            next.append(known);
    }
    write("Folders", next);
}
