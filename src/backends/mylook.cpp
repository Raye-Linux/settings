// SPDX-License-Identifier: GPL-3.0-or-later
#include "mylook.h"

#include "appearance.h"
#include "iconpacks.h"
#include "wallpaper.h"

#include <QBuffer>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QJsonDocument>
#include <QPainter>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QUuid>

#include <algorithm>
#include <memory>

namespace
{
constexpr int stepsKept = 30;
constexpr int pictureEdge = 3840;
constexpr int pictureMaxEdge = 16384;
const QString pictureName = QStringLiteral("background.jpg");
const QString lookName = QStringLiteral("look.json");
const QString kindName = QStringLiteral("raye-look");

bool isId(const QString &id)
{
    static const QRegularExpression shape(QStringLiteral("\\A[0-9a-f]{32}\\z"));
    return shape.match(id).hasMatch();
}

bool isColor(const QString &color)
{
    static const QRegularExpression shape(QStringLiteral("\\A#[0-9a-fA-F]{6}\\z"));
    return shape.match(color).hasMatch();
}

// the name of a wallpaper Raye or another package installed, not a path
bool isWallpaperName(const QString &name)
{
    static const QRegularExpression shape(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9 ._+-]{0,79}\\z"));
    return shape.match(name).hasMatch() && !name.contains(QLatin1String(".."));
}

// the installed wallpaper of that name, "" when this PC does not have it
QString installedWallpaper(const QString &name)
{
    for (const QString &dir : QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation)) {
        const QString path = dir + QLatin1String("/wallpapers/") + name;
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

// what the desktop shows, without looking for every wallpaper on this PC
BackgroundSettings::Current desktopNow()
{
    return BackgroundSettings::readCurrent(
        QStandardPaths::locate(QStandardPaths::GenericConfigLocation, QStringLiteral("plasma-org.kde.plasma.desktop-appletsrc")));
}

bool writeJson(const QString &path, const QJsonObject &object)
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(object).toJson());
    return file.commit();
}

LookStore::Values valuesOf(const QJsonObject &look)
{
    LookStore::Values values;
    const QJsonObject given = look.value(QLatin1String("values")).toObject();
    for (auto it = given.begin(); it != given.end(); ++it) {
        if (it->isString())
            values.insert(it.key(), it->toString());
    }
    return LookStore::checked(values);
}

QJsonObject toJson(const LookStore::Values &values)
{
    QJsonObject object;
    for (auto it = values.cbegin(); it != values.cend(); ++it)
        object.insert(it.key(), it.value());
    return object;
}
}

MyLook::MyLook(QObject *parent)
    : QObject(parent)
{
    reload();
}

QString MyLook::folder()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/raye/my-looks");
}

QString MyLook::pathOf(const QString &id) const
{
    return isId(id) ? folder() + QLatin1Char('/') + id : QString();
}

AppearanceSettings *MyLook::appearance()
{
    if (!m_appearance)
        m_appearance = new AppearanceSettings(this);
    else
        m_appearance->reload();
    return m_appearance;
}

BackgroundSettings *MyLook::background()
{
    if (!m_background)
        m_background = new BackgroundSettings(this);
    return m_background;
}

// --- names and what may come in ------------------------------------------

QString MyLook::cleanName(const QString &name)
{
    QString clean;
    for (const char32_t c : name.toUcs4()) {
        const QChar::Category kind = QChar::category(c);
        // no line breaks, no signs that turn the direction of the text, and no
        // tags: the questions of the page are styled text
        if (c != U'<' && c != U'>' && c != U'&' && kind != QChar::Other_Control && kind != QChar::Other_Format && kind != QChar::Other_Surrogate && kind != QChar::Other_PrivateUse
            && kind != QChar::Separator_Line && kind != QChar::Separator_Paragraph)
            clean += QString::fromUcs4(&c, 1);
    }
    clean = clean.simplified();
    if (clean.size() > 60)
        clean = clean.left(clean.at(59).isHighSurrogate() ? 59 : 60).trimmed();
    return clean;
}

QUrl MyLook::downloadsFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

QString MyLook::fileNameFor(const QString &name)
{
    QString file = cleanName(name);
    static const QRegularExpression bad(QStringLiteral("[/\\\\:*?\"<>|]"));
    file.replace(bad, QStringLiteral("-"));
    while (file.startsWith(QLatin1Char('.')))
        file.remove(0, 1);
    return (file.isEmpty() ? QStringLiteral("Raye") : file) + QLatin1String(".rayelook");
}

QJsonObject MyLook::cleaned(const QJsonObject &look)
{
    QJsonObject clean{{QStringLiteral("kind"), kindName}, {QStringLiteral("format"), 1}};
    clean.insert(QStringLiteral("name"), cleanName(look.value(QLatin1String("name")).toString().left(400)));
    clean.insert(QStringLiteral("values"), toJson(valuesOf(look)));
    const QString mode = look.value(QLatin1String("mode")).toString();
    if (mode == QLatin1String("dark") || mode == QLatin1String("light"))
        clean.insert(QStringLiteral("mode"), mode);
    const QString accent = look.value(QLatin1String("accent")).toString();
    if (isColor(accent))
        clean.insert(QStringLiteral("accent"), accent);
    if (look.value(QLatin1String("accentFromWallpaper")).toBool())
        clean.insert(QStringLiteral("accentFromWallpaper"), true);
    const QString color = look.value(QLatin1String("backgroundColor")).toString();
    if (isColor(color))
        clean.insert(QStringLiteral("backgroundColor"), color);
    const QString wallpaper = look.value(QLatin1String("wallpaper")).toString();
    if (isWallpaperName(wallpaper))
        clean.insert(QStringLiteral("wallpaper"), wallpaper);
    return clean;
}

QImage MyLook::decodePicture(const QByteArray &data)
{
    QByteArray bytes = data;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    reader.setDecideFormatFromContent(true);
    const QByteArray format = reader.format();
    if (format != "png" && format != "jpeg" && format != "jpg" && format != "webp")
        return {};
    QSize size = reader.size();
    if (!size.isValid() || size.isEmpty() || size.width() > pictureMaxEdge || size.height() > pictureMaxEdge)
        return {};
    reader.setAutoTransform(true);
    if (qMax(size.width(), size.height()) > pictureEdge)
        reader.setScaledSize(size.scaled(pictureEdge, pictureEdge, Qt::KeepAspectRatio));
    const QImage image = reader.read();
    if (image.isNull())
        return {};
    // drawn on a new picture: nothing of the file (texts, camera, place) comes along
    QImage drawn(image.size(), QImage::Format_RGB32);
    drawn.fill(Qt::black);
    QPainter p(&drawn);
    p.drawImage(0, 0, image);
    p.end();
    return drawn;
}

// --- reading and applying ---------------------------------------------------

QJsonObject MyLook::current()
{
    QJsonObject look{{QStringLiteral("values"), toJson(LookStore::read())}};
    AppearanceSettings *colors = appearance();
    look.insert(QStringLiteral("mode"), colors->mode());
    look.insert(QStringLiteral("accent"), colors->accentColor().name(QColor::HexRgb));
    look.insert(QStringLiteral("accentFromWallpaper"), colors->accentFromWallpaper());
    const BackgroundSettings::Current desk = desktopNow();
    if (desk.mode == QLatin1String("color")) {
        look.insert(QStringLiteral("backgroundColor"), desk.color.name(QColor::HexRgb));
    } else if (desk.mode == QLatin1String("picture") && desk.image.isLocalFile() && !ownPicture()) {
        const QString name = QFileInfo(desk.image.toLocalFile()).fileName();
        if (isWallpaperName(name) && !installedWallpaper(name).isEmpty())
            look.insert(QStringLiteral("wallpaper"), name);
    }
    return cleaned(look);
}

bool MyLook::ownPicture() const
{
    const BackgroundSettings::Current desk = desktopNow();
    if (desk.mode != QLatin1String("picture") || !desk.image.isLocalFile())
        return false;
    const QFileInfo image(desk.image.toLocalFile());
    return image.isFile() && !image.canonicalFilePath().startsWith(QLatin1String("/usr/"));
}

void MyLook::applyLook(const QJsonObject &look, const QString &pictureFile)
{
    LookStore::write(valuesOf(look));
    IconPacks::refit();

    const QString wallpaper = look.value(QLatin1String("wallpaper")).toString();
    const QColor color(look.value(QLatin1String("backgroundColor")).toString());
    if (!pictureFile.isEmpty())
        background()->setPicture(QUrl::fromLocalFile(pictureFile));
    else if (const QString path = wallpaper.isEmpty() ? QString() : installedWallpaper(wallpaper); !path.isEmpty())
        background()->setPicture(QUrl::fromLocalFile(path));
    else if (color.isValid())
        background()->setColor(color);

    // dark or light is a whole theme and takes a moment; the accent goes last
    AppearanceSettings *colors = appearance();
    const QColor accent(look.value(QLatin1String("accent")).toString());
    const bool automatic = look.value(QLatin1String("accentFromWallpaper")).toBool();
    const bool chosen = valuesOf(look).value(QStringLiteral("rayeshellrc/Appearance/AccentChosen")) == QLatin1String("true");
    const auto paint = [colors, accent, automatic, chosen] {
        if (automatic)
            colors->setAccentFromWallpaper(true);
        else if (accent.isValid() && (accent != colors->accentColor() || colors->accentFromWallpaper()))
            colors->setAccentColor(accent);
        AppearanceSettings::setAccentChosen(chosen);
    };
    const QString mode = look.value(QLatin1String("mode")).toString();
    if (mode.isEmpty() || mode == colors->mode() || !colors->setMode(mode)) {
        paint();
    } else {
        auto waiting = std::make_shared<QMetaObject::Connection>();
        *waiting = connect(colors, &AppearanceSettings::changed, this, [colors, paint, waiting] {
            if (colors->applying())
                return;
            QObject::disconnect(*waiting);
            paint();
        });
    }
    Q_EMIT undoableChanged();
    Q_EMIT looksChanged();
}

// --- undo and reset -----------------------------------------------------------

QStringList MyLook::undoable() const
{
    QStringList parts;
    for (const Step &step : m_steps) {
        if (!parts.contains(step.part))
            parts << step.part;
    }
    return parts;
}

QStringList MyLook::customized() const
{
    QStringList parts;
    for (const QString &part : LookStore::parts()) {
        if (!LookStore::read(part).isEmpty())
            parts << part;
    }
    return parts;
}

void MyLook::remember(const QString &part)
{
    if (!part.isEmpty() && !LookStore::isPart(part))
        return;
    const bool sameStep = !part.isEmpty() && part == m_lastPart && m_sinceLast.isValid() && m_sinceLast.elapsed() < oneStep;
    m_lastPart = part;
    m_sinceLast.start();
    if (sameStep)
        return;
    Step step{part, {}, LookStore::read(part), {}};
    if (part.isEmpty()) {
        step.look = current();
        if (ownPicture())
            step.picture = desktopNow().image.toLocalFile();
    }
    m_steps << step;
    if (m_steps.size() > stepsKept)
        m_steps.removeFirst();
    // the change comes right after this call; the time counts from its end,
    // so a drag is one step on a slow disk too
    QMetaObject::invokeMethod(this, [this] {
        if (m_sinceLast.isValid())
            m_sinceLast.start();
        Q_EMIT undoableChanged();
    }, Qt::QueuedConnection);
}

bool MyLook::undo(const QString &part)
{
    for (qsizetype i = m_steps.size() - 1; i >= 0; --i) {
        if (m_steps.at(i).part != part)
            continue;
        const Step step = m_steps.takeAt(i);
        m_lastPart.clear();
        m_sinceLast.invalidate();
        if (part.isEmpty())
            applyLook(step.look, step.picture);
        else
            LookStore::write(step.values, part);
        Q_EMIT undoableChanged();
        return true;
    }
    return false;
}

bool MyLook::reset(const QString &part)
{
    if (!LookStore::isPart(part) || LookStore::read(part).isEmpty())
        return false;
    m_sinceLast.invalidate();
    remember(part);
    LookStore::write({}, part);
    m_sinceLast.invalidate();
    Q_EMIT undoableChanged();
    return true;
}

bool MyLook::resetAll()
{
    remember(QString());
    LookStore::write({});
    appearance()->setAccentColor(QColor(AppearanceSettings::swatchColors().constFirst()));
    AppearanceSettings::setAccentChosen(false);
    Q_EMIT undoableChanged();
    return true;
}

// --- the saved looks --------------------------------------------------------------

void MyLook::reload()
{
    struct Item {
        qint64 when;
        QVariantMap map;
    };
    QList<Item> items;
    const QDir dir(folder());
    for (const QString &id : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QJsonObject look = load(id);
        if (look.isEmpty())
            continue;
        const QString picture = pathOf(id) + QLatin1Char('/') + pictureName;
        const QString wallpaper = look.value(QLatin1String("wallpaper")).toString();
        const QString shown = QFileInfo::exists(picture) ? picture : wallpaper.isEmpty() ? QString() : installedWallpaper(wallpaper);
        const bool night = look.value(QLatin1String("mode")).toString(QStringLiteral("dark")) == QLatin1String("dark");
        const QString preview = QFileInfo(shown).isDir() ? BackgroundSettings::packagePreview(shown, night) : shown;
        const QString style = valuesOf(look).value(QStringLiteral("rayeshellrc/Appearance/Look"), QStringLiteral("windows11"));
        items << Item{QFileInfo(pathOf(id) + QLatin1Char('/') + lookName).lastModified().toMSecsSinceEpoch(),
                      {{QStringLiteral("id"), id},
                       {QStringLiteral("name"), look.value(QLatin1String("name")).toString()},
                       {QStringLiteral("mode"), look.value(QLatin1String("mode")).toString(QStringLiteral("dark"))},
                       {QStringLiteral("accent"), QColor(look.value(QLatin1String("accent")).toString(QStringLiteral("#7b3cff")))},
                       {QStringLiteral("style"), style},
                       {QStringLiteral("hasPicture"), QFileInfo::exists(picture)},
                       {QStringLiteral("picture"), preview.isEmpty() ? QUrl() : QUrl::fromLocalFile(preview)},
                       {QStringLiteral("color"), QColor(look.value(QLatin1String("backgroundColor")).toString(QStringLiteral("#141318")))}}};
    }
    std::stable_sort(items.begin(), items.end(), [](const Item &a, const Item &b) { return a.when > b.when; });
    m_looks.clear();
    for (const Item &item : std::as_const(items))
        m_looks << item.map;
    Q_EMIT looksChanged();
}

QJsonObject MyLook::load(const QString &id) const
{
    if (!isId(id))
        return {};
    QFile file(pathOf(id) + QLatin1Char('/') + lookName);
    if (!file.open(QIODevice::ReadOnly) || file.size() > maxFileSize)
        return {};
    const QJsonObject look = QJsonDocument::fromJson(file.readAll()).object();
    return look.value(QLatin1String("kind")).toString() == kindName ? cleaned(look) : QJsonObject();
}

QString MyLook::add(QJsonObject look, const QImage &picture)
{
    const QString id = QUuid::createUuid().toString(QUuid::Id128);
    const QString path = pathOf(id);
    if (!QDir().mkpath(path))
        return {};
    const bool drawn = picture.isNull() || picture.save(path + QLatin1Char('/') + pictureName, "JPEG", 92);
    if (!drawn || !writeJson(path + QLatin1Char('/') + lookName, look)) {
        QDir(path).removeRecursively();
        return {};
    }
    reload();
    return id;
}

QString MyLook::save(const QString &name)
{
    const QString clean = cleanName(name);
    if (clean.isEmpty())
        return {};
    QJsonObject look = current();
    look.insert(QStringLiteral("name"), clean);
    QImage picture;
    if (ownPicture()) {
        QFile file(desktopNow().image.toLocalFile());
        if (file.open(QIODevice::ReadOnly) && file.size() <= 200 * 1024 * 1024)
            picture = decodePicture(file.readAll());
    }
    return add(look, picture);
}

bool MyLook::rename(const QString &id, const QString &name)
{
    QJsonObject look = load(id);
    const QString clean = cleanName(name);
    if (look.isEmpty() || clean.isEmpty())
        return false;
    look.insert(QStringLiteral("name"), clean);
    const bool ok = writeJson(pathOf(id) + QLatin1Char('/') + lookName, look);
    reload();
    return ok;
}

bool MyLook::remove(const QString &id)
{
    const QString path = pathOf(id);
    if (path.isEmpty() || !QFileInfo::exists(path + QLatin1Char('/') + lookName))
        return false;
    // only what a look is made of: the picture may still be on the desktop
    bool inUse = false;
    {
        const BackgroundSettings::Current desk = desktopNow();
        inUse = desk.mode == QLatin1String("picture") && desk.image.toLocalFile() == path + QLatin1Char('/') + pictureName;
    }
    const bool ok = QFile::remove(path + QLatin1Char('/') + lookName);
    if (!inUse) {
        QFile::remove(path + QLatin1Char('/') + pictureName);
        QDir().rmdir(path);
    }
    reload();
    return ok;
}

bool MyLook::apply(const QString &id)
{
    const QJsonObject look = load(id);
    if (look.isEmpty())
        return false;
    remember(QString());
    const QString picture = pathOf(id) + QLatin1Char('/') + pictureName;
    applyLook(look, QFileInfo::exists(picture) ? picture : QString());
    Q_EMIT applied(look.value(QLatin1String("name")).toString());
    return true;
}

bool MyLook::exportTo(const QString &id, const QUrl &file, bool withPicture)
{
    QJsonObject look = load(id);
    if (look.isEmpty() || !file.isLocalFile())
        return false;
    QFile picture(pathOf(id) + QLatin1Char('/') + pictureName);
    if (withPicture && picture.open(QIODevice::ReadOnly))
        look.insert(QStringLiteral("picture"), QString::fromLatin1(picture.readAll().toBase64()));
    return writeJson(file.toLocalFile(), look);
}

QString MyLook::importFrom(const QUrl &file)
{
    m_error = QStringLiteral("read");
    const QFileInfo info(file.toLocalFile());
    if (!file.isLocalFile() || !info.isFile())
        return {};
    QFile source(info.filePath());
    if (!source.open(QIODevice::ReadOnly))
        return {};
    // read, not trusted: the size on disk can change meanwhile
    const QByteArray bytes = source.read(maxFileSize + 1);
    m_error = QStringLiteral("size");
    if (bytes.size() > maxFileSize)
        return {};
    m_error = QStringLiteral("format");
    const QJsonObject given = QJsonDocument::fromJson(bytes).object();
    if (given.value(QLatin1String("kind")).toString() != kindName || given.value(QLatin1String("format")).toInt() != 1)
        return {};
    QImage picture;
    if (given.contains(QLatin1String("picture"))) {
        const auto decoded = QByteArray::fromBase64Encoding(given.value(QLatin1String("picture")).toString().toLatin1());
        if (decoded)
            picture = decodePicture(*decoded);
        if (picture.isNull())
            return {};
    }
    QJsonObject look = cleaned(given);
    if (look.value(QLatin1String("name")).toString().isEmpty())
        look.insert(QStringLiteral("name"), cleanName(info.completeBaseName()));
    if (look.value(QLatin1String("name")).toString().isEmpty())
        look.insert(QStringLiteral("name"), QStringLiteral("Raye"));
    const QString id = add(look, picture);
    m_error = id.isEmpty() ? QStringLiteral("write") : QString();
    return id;
}
