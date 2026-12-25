// SPDX-License-Identifier: GPL-3.0-or-later
#include "appicons.h"

#include "defaultapps.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <QCollator>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QBuffer>
#include <QPainter>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>

namespace
{
constexpr int maxEdge = 8192;
constexpr qint64 maxFile = 32 * 1024 * 1024;
// how Raye knows its own files again in a folder others write to as well
const QByteArray mark = QByteArrayLiteral("<!-- raye-app-icon -->");

QString iconsHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/icons/");
}

bool isOurs(const QString &path)
{
    QFile f(path);
    return !QFileInfo(path).isSymLink() && f.open(QIODevice::ReadOnly) && f.read(mark.size()) == mark;
}

// an icon that is in the person's folder already (an icon pack's, or one
// they put there) waits under this name until the picture is taken back
const QString kept = QStringLiteral(".raye-kept");
const QStringList endings{QStringLiteral(".png"), QStringLiteral(".svg"), QStringLiteral(".svgz"), QStringLiteral(".xpm")};

bool thereIs(const QString &path)
{
    // a link to nothing is there too
    return QFileInfo::exists(path) || QFileInfo(path).isSymLink();
}

// what raye-icons keeps about the icons it drew in the accent colour
QString accentIcons()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/raye/accent-icons/");
}

QSet<QString> drawnInAccent()
{
    QFile list(accentIcons() + QLatin1String("files"));
    if (!list.open(QIODevice::ReadOnly))
        return {};
    const QStringList names = QString::fromUtf8(list.readAll()).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    return QSet<QString>(names.cbegin(), names.cend());
}

// a picture went away: the icon under it is drawn in the accent of today
void drawInAccent()
{
    if (!QFile::remove(accentIcons() + QLatin1String("stamp")))
        return;
    const QString tool = QStandardPaths::findExecutable(QStringLiteral("raye-icons"), {QStringLiteral("/usr/libexec")});
    if (!tool.isEmpty())
        QProcess::startDetached(tool, {QStringLiteral("update")});
}

bool putAside(const QString &base, const QSet<QString> &accent)
{
    for (const QString &ending : endings) {
        const QString path = base + ending;
        if (!thereIs(path) || isOurs(path))
            continue;
        // one of raye-icons is drawn again when it is needed, not kept
        const bool gone = accent.contains(path.mid(iconsHome().size())) ? QFile::remove(path) : QFile::rename(path, path + kept);
        if (!gone)
            return false;
    }
    return true;
}

void bringBack(const QString &base)
{
    for (const QString &ending : endings) {
        if (thereIs(base + ending + kept) && !thereIs(base + ending))
            QFile::rename(base + ending + kept, base + ending);
    }
}

// a vector file around the picture: Raye's themes only take .svg
QByteArray svgOf(const QByteArray &png)
{
    const QByteArray size = QByteArray::number(AppIcons::pictureSize);
    return mark + "\n<svg xmlns=\"http://www.w3.org/2000/svg\" xmlns:xlink=\"http://www.w3.org/1999/xlink\" width=\"" + size + "\" height=\"" + size
        + "\" viewBox=\"0 0 " + size + ' ' + size + "\"><image width=\"" + size + "\" height=\"" + size + "\" xlink:href=\"data:image/png;base64,"
        + png.toBase64() + "\"/></svg>\n";
}

// the folders of a theme that hold the icons of apps, as its index says
QStringList appFolders(const QString &theme)
{
    const QString index = QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/%1/index.theme").arg(theme));
    if (index.isEmpty())
        return {};
    const KConfig config(index, KConfig::SimpleConfig);
    const QStringList all = config.group(QStringLiteral("Icon Theme")).readEntry("Directories", QStringList());
    QStringList folders;
    for (const QString &folder : all) {
        const KConfigGroup g = config.group(folder);
        if (g.readEntry("Context", QString()).compare(QLatin1String("Applications"), Qt::CaseInsensitive) == 0 && !folder.contains(QLatin1String(".."))
            && !folder.startsWith(QLatin1Char('/')))
            folders << folder;
    }
    return folders;
}
}

AppIcons::AppIcons(QObject *parent)
    : QObject(parent)
    , m_watcher(KConfigWatcher::create(KSharedConfig::openConfig(QStringLiteral("kdeglobals"))))
{
    readApps();
    // raye-icons tells when its icons are there, once for each kind of icon
    m_drawn.setSingleShot(true);
    m_drawn.setInterval(300);
    connect(&m_drawn, &QTimer::timeout, this, &AppIcons::appsChanged);
    QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"), this,
                                          SLOT(iconsDrawn()));
    // a pack chosen above, a look put on: the page follows
    connect(m_watcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &group) {
        if (group.name() == QLatin1String("Icons") || group.name() == QLatin1String("Raye"))
            Q_EMIT styleChanged();
        if (group.name() == QLatin1String("Icons"))
            iconsDrawn();
    });
}

void AppIcons::iconsDrawn()
{
    m_drawn.start();
}

// --- the icon style -------------------------------------------------------------

namespace
{
KConfigGroup styleGroup()
{
    return KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("Raye"));
}

// the word of the file, or the usual one for a word nobody knows
QString wordOf(const char *key, const QStringList &known)
{
    const QString word = styleGroup().readEntry(key, QString());
    return known.contains(word) ? word : known.constFirst();
}

const QStringList allColors{QStringLiteral("normal"), QStringLiteral("dark"), QStringLiteral("one")};
const QStringList allOutlines{QStringLiteral("off"), QStringLiteral("thin"), QStringLiteral("thick")};
const QStringList allOutlineColors{QStringLiteral("auto"), QStringLiteral("accent"), QStringLiteral("white"), QStringLiteral("black")};
}

QString AppIcons::colors() const
{
    const KConfigGroup g = styleGroup();
    return g.readEntry("OneColorIcons", false) ? QStringLiteral("one") : g.readEntry("DarkIcons", false) ? QStringLiteral("dark") : QStringLiteral("normal");
}

QString AppIcons::outline() const
{
    const QString outline = wordOf("IconOutline", allOutlines);
    // icons in one colour are lines: they always have one
    return outline == QLatin1String("off") && colors() == QLatin1String("one") ? QStringLiteral("thin") : outline;
}

QString AppIcons::outlineColor() const
{
    // and it is in the accent until another one is chosen
    if (colors() == QLatin1String("one") && wordOf("IconOutline", allOutlines) == QLatin1String("off"))
        return QStringLiteral("accent");
    return wordOf("IconOutlineColor", allOutlineColors);
}

bool AppIcons::styled() const
{
    return colors() != QLatin1String("normal") || outline() != QLatin1String("off");
}

void AppIcons::setStyle(const QString &colors, const QString &outline, const QString &outlineColor)
{
    if (!allColors.contains(colors) || !allOutlines.contains(outline) || !allOutlineColors.contains(outlineColor))
        return;
    const bool one = colors == QLatin1String("one");
    // the usual line of one colour needs no key, as before there was a choice
    const bool line = outline != QLatin1String("off") && !(one && outline == QLatin1String("thin") && outlineColor == QLatin1String("accent"));
    const QList<std::pair<const char *, QString>> wanted{
        {"OneColorIcons", one ? QStringLiteral("true") : QString()},
        {"DarkIcons", colors == QLatin1String("dark") ? QStringLiteral("true") : QString()},
        {"IconOutline", line ? outline : QString()},
        {"IconOutlineColor", line && outlineColor != QLatin1String("auto") ? outlineColor : QString()},
    };
    // raye-icons watches this file and draws the icons
    KConfigGroup g = styleGroup();
    bool changed = false;
    for (const auto &[key, value] : wanted) {
        if (g.readEntry(key, QString()) == value)
            continue;
        changed = true;
        if (value.isEmpty())
            g.deleteEntry(key, KConfig::Notify);
        else
            g.writeEntry(key, value, KConfig::Notify);
    }
    if (!changed)
        return;
    g.sync();
    Q_EMIT styleChanged();
}

bool AppIcons::rayeIcons() const
{
    const QString theme = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("Icons")).readEntry("Theme", QStringLiteral("Raye"));
    return theme == QLatin1String("Raye") || theme == QLatin1String("Raye-Dark");
}

bool AppIcons::isIconName(const QString &name)
{
    static const QRegularExpression shape(QStringLiteral("\\A[A-Za-z0-9_][A-Za-z0-9 ._+@-]{0,199}\\z"));
    return shape.match(name).hasMatch();
}

QString AppIcons::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/raye/app-icons");
}

QStringList AppIcons::themes()
{
    KSharedConfigPtr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    QStringList list{QStringLiteral("Raye"), QStringLiteral("Raye-Dark")};
    const QString current = globals->group(QStringLiteral("Icons")).readEntry("Theme", QString());
    if (isIconName(current) && !list.contains(current))
        list << current;
    return list;
}

// --- the list ------------------------------------------------------------------

void AppIcons::readApps()
{
    m_apps.clear();
    QSet<QString> seen;
    const QHash<QString, AppEntry> entries = AppEntries::scan(AppEntries::folders());
    for (const AppEntry &e : entries) {
        // two entries of one icon (an app and its other window) are one line
        if (e.noDisplay || !isIconName(e.iconName) || seen.contains(e.iconName))
            continue;
        seen.insert(e.iconName);
        m_apps << App{e.name, e.iconName};
    }
    QCollator byName;
    byName.setCaseSensitivity(Qt::CaseInsensitive);
    std::sort(m_apps.begin(), m_apps.end(), [&byName](const App &a, const App &b) { return byName.compare(a.name, b.name) < 0; });
}

QVariantList AppIcons::apps() const
{
    QVariantList list;
    QString drawn; // the folder of the icons in a style, for day or night
    QSet<QString> drawnHere;
    if (styled() && rayeIcons()) {
        const QString theme = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("Icons")).readEntry("Theme", QStringLiteral("Raye"));
        drawn = theme + QLatin1String("/apps/24/");
        drawnHere = drawnInAccent();
    }
    for (const App &app : m_apps) {
        if (!m_search.isEmpty() && !app.name.contains(m_search, Qt::CaseInsensitive))
            continue;
        const QFileInfo own(folder() + QLatin1Char('/') + app.icon + QLatin1String(".png"));
        QUrl picture;
        if (own.exists()) {
            picture = QUrl::fromLocalFile(own.filePath());
        } else if (!drawn.isEmpty()) {
            // by its file: an icon asked for by name stays the one this
            // window showed before
            const QString path = iconsHome() + drawn + app.icon + QLatin1String(".svg");
            if (drawnHere.contains(path.mid(iconsHome().size())))
                picture = QUrl::fromLocalFile(path);
        }
        list << QVariantMap{{QStringLiteral("name"), app.name},
                            {QStringLiteral("icon"), app.icon},
                            {QStringLiteral("own"), own.exists()},
                            {QStringLiteral("picture"), picture}};
    }
    return list;
}

int AppIcons::changedCount() const
{
    return int(QDir(folder()).entryList({QStringLiteral("*.png")}, QDir::Files).size());
}

void AppIcons::setSearchText(const QString &text)
{
    if (text == m_search)
        return;
    m_search = text;
    Q_EMIT appsChanged();
}

// --- pictures ------------------------------------------------------------------

QImage AppIcons::squarePicture(const QString &path)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || file.size() > maxFile || !file.open(QIODevice::ReadOnly))
        return {};
    QImageReader reader(&file);
    reader.setDecideFormatFromContent(true);
    const QByteArray format = reader.format();
    if (format != "png" && format != "jpeg" && format != "jpg" && format != "webp")
        return {};
    const QSize size = reader.size();
    if (size.isEmpty() || size.width() > maxEdge || size.height() > maxEdge)
        return {};
    reader.setAutoTransform(true);
    QImage image = reader.read();
    if (image.isNull())
        return {};
    image = image.scaled(pictureSize, pictureSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    QImage square(pictureSize, pictureSize, QImage::Format_ARGB32_Premultiplied);
    square.fill(Qt::transparent);
    QPainter p(&square);
    p.drawImage((pictureSize - image.width()) / 2, (pictureSize - image.height()) / 2, image);
    return square;
}

bool AppIcons::put(const QString &icon, const QString &theme, const QByteArray &svg)
{
    const QStringList folders = appFolders(theme);
    const QSet<QString> accent = drawnInAccent();
    for (const QString &sub : folders) {
        const QString dir = iconsHome() + theme + QLatin1Char('/') + sub;
        const QString base = dir + QLatin1Char('/') + icon;
        QSaveFile file(base + QLatin1String(".svg"));
        if (!QDir().mkpath(dir) || !putAside(base, accent) || !file.open(QIODevice::WriteOnly) || file.write(svg) != svg.size() || !file.commit())
            return false;
    }
    return true;
}

bool AppIcons::dress(const QString &theme)
{
    bool ok = isIconName(theme);
    const QFileInfoList pictures = QDir(folder()).entryInfoList({QStringLiteral("*.png")}, QDir::Files);
    for (const QFileInfo &picture : pictures) {
        QFile file(picture.filePath());
        const QString icon = picture.completeBaseName();
        if (ok && isIconName(icon) && file.open(QIODevice::ReadOnly))
            ok = put(icon, theme, svgOf(file.readAll()));
    }
    return ok;
}

QString AppIcons::setPicture(const QString &icon, const QUrl &file)
{
    if (!isIconName(icon))
        return QStringLiteral("write");
    const QImage picture = file.isLocalFile() ? squarePicture(file.toLocalFile()) : QImage();
    if (picture.isNull())
        return QStringLiteral("read");
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "PNG");
    QSaveFile keep(folder() + QLatin1Char('/') + icon + QLatin1String(".png"));
    bool ok = QDir().mkpath(folder()) && keep.open(QIODevice::WriteOnly) && keep.write(png) == png.size() && keep.commit();
    const QStringList dressed = themes();
    for (const QString &theme : dressed)
        ok = ok && put(icon, theme, svgOf(png));
    if (!ok)
        take(icon);
    tellApps();
    Q_EMIT appsChanged();
    return ok ? QString() : QStringLiteral("write");
}

void AppIcons::take(const QString &icon)
{
    QFile::remove(folder() + QLatin1Char('/') + icon + QLatin1String(".png"));
    // every theme of the person's folder: a pack used before may have one
    const QStringList own = QDir(iconsHome()).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &theme : own) {
        const QStringList folders = appFolders(theme);
        for (const QString &sub : folders) {
            const QString base = iconsHome() + theme + QLatin1Char('/') + sub + QLatin1Char('/') + icon;
            if (isOurs(base + QLatin1String(".svg")))
                QFile::remove(base + QLatin1String(".svg"));
            bringBack(base);
        }
    }
}

void AppIcons::reset(const QString &icon)
{
    if (!isIconName(icon))
        return;
    take(icon);
    drawInAccent();
    tellApps();
    Q_EMIT appsChanged();
}

QUrl AppIcons::picturesFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::PicturesLocation));
}

void AppIcons::resetAll()
{
    const QFileInfoList pictures = QDir(folder()).entryInfoList({QStringLiteral("*.png")}, QDir::Files);
    for (const QFileInfo &picture : pictures)
        take(picture.completeBaseName());
    drawInAccent();
    tellApps();
    Q_EMIT appsChanged();
}

// what KDE's own icon page sends: every running app reads its icons again
void AppIcons::tellApps()
{
    for (int group = 0; group < 6; ++group) {
        QDBusMessage message = QDBusMessage::createSignal(QStringLiteral("/KIconLoader"), QStringLiteral("org.kde.KIconLoader"), QStringLiteral("iconChanged"));
        message << group;
        QDBusConnection::sessionBus().send(message);
    }
}
