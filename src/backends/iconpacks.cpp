// SPDX-License-Identifier: GPL-3.0-or-later
#include "iconpacks.h"

#include "appicons.h"

#include <KArchive>
#include <KCompressionDevice>
#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KTar>
#include <KZip>
#include <QColor>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPointer>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTemporaryFile>
#include <QThreadPool>

#include <algorithm>
#include <cstdlib>
#include <limits>
#include <memory>

namespace
{
// tells the packs added here from every other folder of icons
const QString markName = QStringLiteral(".raye-icon-pack");
const QString indexName = QStringLiteral("index.theme");
const QString rayeDark = QStringLiteral("Raye-Dark");
const QString rayeLight = QStringLiteral("Raye");

struct Work {
    IconPacks::Limits limits;
    QString root; // the staging folder: one folder per theme
    QStringList themes;
    qint64 bytes = 0;
    int files = 0;
    bool tooLarge = false;
    bool writeFailed = false;
    struct Link {
        QString path; // relative to root
        QString target;
    };
    QList<Link> links;
};

bool isName(const QString &name)
{
    if (name.isEmpty() || name.size() > 200 || name == QLatin1String(".") || name == QLatin1String("..") || name.contains(QLatin1Char('/')))
        return false;
    return std::none_of(name.cbegin(), name.cend(), [](QChar c) { return c.category() == QChar::Other_Control; });
}

bool isPicture(const QString &name)
{
    return name.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive) || name.endsWith(QLatin1String(".png"), Qt::CaseInsensitive);
}

void unpack(const KArchiveDirectory *dir, const QString &relative, int depth, Work &work)
{
    if (depth > work.limits.depth)
        return;
    const QStringList names = dir->entries();
    for (const QString &name : names) {
        if (work.tooLarge || work.writeFailed)
            return;
        const KArchiveEntry *entry = dir->entry(name);
        if (!entry || !isName(name))
            continue;
        if (++work.files > work.limits.files) {
            work.tooLarge = true;
            return;
        }
        const QString path = relative + QLatin1Char('/') + name;
        if (!entry->symLinkTarget().isEmpty()) {
            if (IconPacks::isSafeLink(entry->symLinkTarget()))
                work.links << Work::Link{path, entry->symLinkTarget()};
            continue;
        }
        if (entry->isDirectory()) {
            unpack(static_cast<const KArchiveDirectory *>(entry), path, depth + 1, work);
            continue;
        }
        const auto *file = static_cast<const KArchiveFile *>(entry);
        if (!isPicture(name) || file->size() <= 0 || file->size() > work.limits.file)
            continue;
        work.bytes += file->size();
        if (work.bytes > work.limits.unpacked) {
            work.tooLarge = true;
            return;
        }
        // never more than the size it told
        const std::unique_ptr<QIODevice> source(file->createDevice());
        const QByteArray data = source ? source->read(file->size()) : QByteArray();
        const bool png = name.endsWith(QLatin1String(".png"), Qt::CaseInsensitive);
        if (data.isEmpty() || (png ? !data.startsWith("\x89PNG\r\n\x1a\n") : !IconPacks::isSafeSvg(data)))
            continue;
        QFile out(work.root + QLatin1Char('/') + path);
        if (!QDir().mkpath(QFileInfo(out).path()) || !out.open(QIODevice::WriteOnly | QIODevice::NewOnly) || out.write(data) != data.size())
            work.writeFailed = true;
    }
}

// links last, so no file was ever written through one; only those that
// stay inside the themes of this pack
void makeLinks(const Work &work)
{
    for (const Work::Link &link : work.links) {
        const QString dir = QFileInfo(link.path).path();
        const QString goal = QDir::cleanPath(dir + QLatin1Char('/') + link.target);
        if (!work.themes.contains(goal.section(QLatin1Char('/'), 0, 0)) || goal.count(QLatin1Char('/')) < 1)
            continue;
        const QString path = work.root + QLatin1Char('/') + link.path;
        if (!QFileInfo::exists(path) && QDir().mkpath(QFileInfo(path).path()))
            QFile::link(link.target, path);
    }
}

int number(const KConfigGroup &g, const char *key, int otherwise)
{
    return qBound(0, g.readEntry(key, otherwise), 2048);
}

QString plain(const QString &text)
{
    QString clean;
    for (const QChar c : text) {
        // no tags: some texts of the page are styled ones
        if (c != QLatin1Char('<') && c != QLatin1Char('>') && c != QLatin1Char('&') && c.category() != QChar::Other_Control
            && c.category() != QChar::Other_Format && !c.isSurrogate())
            clean += c;
    }
    return clean.simplified().left(60);
}

// the index of a theme, written anew; false when it is none
bool writeIndex(const KArchiveFile *file, const QString &theme, const QString &root)
{
    if (!file || file->size() > 2 * 1024 * 1024)
        return false;
    QTemporaryFile copy;
    if (!copy.open() || copy.write(file->data()) < 0 || !copy.flush())
        return false;
    const KConfig in(copy.fileName(), KConfig::SimpleConfig);
    const KConfigGroup head = in.group(QStringLiteral("Icon Theme"));
    if (head.readEntry("Hidden", false) && !head.hasKey("Directories"))
        return false;
    static const QRegularExpression folderShape(QStringLiteral("\\A[A-Za-z0-9_@+-][A-Za-z0-9 ._@+-]*(/[A-Za-z0-9_@+-][A-Za-z0-9 ._@+-]*)*\\z"));
    static const QRegularExpression word(QStringLiteral("\\A[A-Za-z]{1,40}\\z"));
    const QString home = root + QLatin1Char('/') + theme;
    KConfig out(home + QLatin1Char('/') + indexName, KConfig::SimpleConfig);
    KConfigGroup g = out.group(QStringLiteral("Icon Theme"));
    int found = 0;
    for (const char *key : {"Directories", "ScaledDirectories"}) {
        QStringList folders;
        const QStringList given = head.readEntry(key, QStringList());
        for (const QString &folder : given) {
            if (folders.size() >= 2000 || folders.contains(folder) || !folderShape.match(folder).hasMatch() || !QFileInfo(home + QLatin1Char('/') + folder).isDir())
                continue;
            const KConfigGroup from = in.group(folder);
            KConfigGroup to = out.group(folder);
            to.writeEntry("Size", qMax(1, number(from, "Size", 48)));
            for (const char *size : {"Scale", "MinSize", "MaxSize", "Threshold"}) {
                if (from.hasKey(size))
                    to.writeEntry(size, number(from, size, 1));
            }
            for (const char *text : {"Type", "Context"}) {
                const QString value = from.readEntry(text, QString());
                if (word.match(value).hasMatch())
                    to.writeEntry(text, value);
            }
            folders << folder;
        }
        if (!folders.isEmpty())
            g.writeEntry(key, folders);
        found += int(folders.size());
    }
    const QString name = plain(head.readEntry("Name", QString()));
    g.writeEntry("Name", name.isEmpty() ? theme : name);
    g.writeEntry("Comment", plain(head.readEntry("Comment", QString())));
    QStringList inherits;
    const QStringList parents = head.readEntry("Inherits", QStringList());
    for (const QString &parent : parents) {
        if (AppIcons::isIconName(parent) && parent != theme && inherits.size() < 10)
            inherits << parent;
    }
    // what a pack does not draw comes from the desktop's own icons
    for (const QString &own : {QStringLiteral("breeze"), QStringLiteral("hicolor")}) {
        inherits.removeAll(own);
        inherits << own;
    }
    g.writeEntry("Inherits", inherits);
    if (head.readEntry("FollowsColorScheme", false))
        g.writeEntry("FollowsColorScheme", true);
    return found > 0 && out.sync();
}

// the archive, opened; a compressed one is unpacked to `plainTar` first, so
// a small file that grows without end stops at the limit
std::unique_ptr<KArchive> openArchive(const QString &path, QTemporaryFile &plainTar, const IconPacks::Limits &limits, bool &tooLarge)
{
    QFile file(path);
    if (!QFileInfo(path).isFile() || !file.open(QIODevice::ReadOnly))
        return {};
    if (file.size() > limits.archive) {
        tooLarge = true;
        return {};
    }
    const QByteArray start = file.read(6);
    file.close();
    std::unique_ptr<KArchive> archive;
    if (start.startsWith("PK\x03\x04")) {
        archive = std::make_unique<KZip>(path);
    } else {
        KCompressionDevice::CompressionType type = KCompressionDevice::None;
        if (start.startsWith("\x1f\x8b"))
            type = KCompressionDevice::GZip;
        else if (start.startsWith("BZh"))
            type = KCompressionDevice::BZip2;
        else if (start.startsWith("\xfd" "7zXZ"))
            type = KCompressionDevice::Xz;
        else if (start.startsWith("\x28\xb5\x2f\xfd"))
            type = KCompressionDevice::Zstd;
        KCompressionDevice in(path, type);
        if (!in.open(QIODevice::ReadOnly) || !plainTar.open())
            return {};
        qint64 total = 0;
        QByteArray block(1024 * 1024, Qt::Uninitialized);
        for (qint64 n = in.read(block.data(), block.size()); n > 0; n = in.read(block.data(), block.size())) {
            total += n;
            if (total > limits.unpacked) {
                tooLarge = true;
                return {};
            }
            if (plainTar.write(block.constData(), n) != n)
                return {};
        }
        plainTar.flush();
        archive = std::make_unique<KTar>(plainTar.fileName(), QStringLiteral("application/x-tar"));
    }
    return archive->open(QIODevice::ReadOnly) ? std::move(archive) : nullptr;
}

// icons of that name that did not come from here: the system's, or the person's
bool isTaken(const QString &theme, const QString &icons)
{
    const QStringList dirs = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
    for (const QString &dir : dirs) {
        const QString path = dir + QLatin1String("/icons/") + theme;
        if (QFileInfo::exists(path) && QDir::cleanPath(path) != QDir::cleanPath(icons + QLatin1Char('/') + theme))
            return true;
    }
    const QString mine = icons + QLatin1Char('/') + theme;
    return QFileInfo::exists(mine) && !IconPacks::isPack(mine);
}
}

IconPacks::IconPacks(QObject *parent)
    : QObject(parent)
{
}

bool IconPacks::isPack(const QString &folder)
{
    return !QFileInfo(folder).isSymLink() && QFileInfo(folder + QLatin1Char('/') + markName).isFile();
}

bool IconPacks::isSafeSvg(const QByteArray &svg)
{
    // pictures only: no code, and nothing read from another file or the web
    static const QRegularExpression bad(QStringLiteral("<!ENTITY|<script|javascript:|\\bon[a-z]+\\s*=|<foreignObject"
                                                       "|href\\s*=\\s*[\"']\\s*(?!#|data:image/)|url\\(\\s*[\"']?\\s*(?!#)"),
                                        QRegularExpression::CaseInsensitiveOption);
    const QString text = QString::fromUtf8(svg);
    return text.contains(QLatin1String("<svg")) && !bad.match(text).hasMatch();
}

bool IconPacks::isSafeLink(const QString &target)
{
    // up first, then down: "a/../.." could leave through a link called a
    static const QRegularExpression shape(QStringLiteral("\\A(\\.\\./){0,6}([^/.\\x00-\\x1f][^/\\x00-\\x1f]*)(/[^/.\\x00-\\x1f][^/\\x00-\\x1f]*)*\\z"));
    return target.size() < 500 && shape.match(target).hasMatch();
}

QStringList IconPacks::install(const QString &file, const QString &icons, QString *why, const Limits &limits)
{
    const auto stop = [why](const char *reason) {
        *why = QString::fromLatin1(reason);
        return QStringList();
    };
    // the staging folder is on the same disk: the last step is a rename
    if (!QDir().mkpath(icons))
        return stop("write");
    QTemporaryDir staging(icons + QLatin1String("/.raye-pack-XXXXXX"));
    QTemporaryFile plainTar(icons + QLatin1String("/.raye-tar-XXXXXX"));
    if (!staging.isValid())
        return stop("write");
    bool tooLarge = false;
    const std::unique_ptr<KArchive> archive = openArchive(file, plainTar, limits, tooLarge);
    if (tooLarge)
        return stop("size");
    if (!archive || !archive->directory())
        return stop("read");

    // the themes are the folders with an index: at the top, or one below
    QHash<QString, const KArchiveDirectory *> themes;
    const auto look = [&themes](const KArchiveDirectory *dir) {
        const QStringList names = dir->entries();
        for (const QString &name : names) {
            const KArchiveEntry *entry = dir->entry(name);
            if (!entry || !entry->isDirectory() || !AppIcons::isIconName(name) || themes.size() >= 20)
                continue;
            const auto *folder = static_cast<const KArchiveDirectory *>(entry);
            const KArchiveEntry *index = folder->entry(indexName);
            if (index && index->isFile())
                themes.insert(name, folder);
        }
    };
    look(archive->directory());
    if (themes.isEmpty()) {
        const QStringList names = archive->directory()->entries();
        for (const QString &name : names) {
            const KArchiveEntry *entry = archive->directory()->entry(name);
            if (entry && entry->isDirectory())
                look(static_cast<const KArchiveDirectory *>(entry));
        }
    }
    if (themes.isEmpty())
        return stop("read");
    for (auto it = themes.cbegin(); it != themes.cend(); ++it) {
        if (isTaken(it.key(), icons))
            return stop("taken");
    }

    Work work;
    work.limits = limits;
    work.root = staging.path();
    work.themes = themes.keys();
    for (auto it = themes.cbegin(); it != themes.cend() && !work.tooLarge && !work.writeFailed; ++it) {
        QDir().mkpath(work.root + QLatin1Char('/') + it.key());
        unpack(it.value(), it.key(), 0, work);
    }
    if (work.tooLarge)
        return stop("size");
    if (work.writeFailed)
        return stop("write");
    makeLinks(work);

    QStringList done;
    for (auto it = themes.cbegin(); it != themes.cend(); ++it) {
        const QString from = work.root + QLatin1Char('/') + it.key();
        const QString to = icons + QLatin1Char('/') + it.key();
        // a theme that draws nothing (cursors only) is left out
        if (!writeIndex(static_cast<const KArchiveFile *>(it.value()->entry(indexName)), it.key(), work.root))
            continue;
        QFile mark(from + QLatin1Char('/') + markName);
        if (!mark.open(QIODevice::WriteOnly))
            return stop("write");
        mark.close();
        // the same pack again: the new one takes its place
        const QString old = work.root + QLatin1String("/.old-") + it.key();
        if (QFileInfo::exists(to) && !QDir().rename(to, old))
            return stop("write");
        if (!QDir().rename(from, to)) {
            QDir().rename(old, to);
            return stop("write");
        }
        done << it.key();
    }
    return done.isEmpty() ? stop("read") : done;
}

// --- the page --------------------------------------------------------------------

QString IconPacks::iconsHome()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QLatin1String("/icons");
}

QString IconPacks::current()
{
    KSharedConfigPtr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->reparseConfiguration();
    return globals->group(QStringLiteral("Icons")).readEntry("Theme", QString());
}

// the folder icon of a pack, the size nearest to a card's
static QUrl folderPicture(const QString &pack, const KConfig &index)
{
    constexpr int wanted = 48;
    QUrl best;
    int distance = std::numeric_limits<int>::max();
    const QStringList folders = index.group(QStringLiteral("Icon Theme")).readEntry("Directories", QStringList());
    for (const QString &folder : folders) {
        const int away = std::abs(index.group(folder).readEntry("Size", 0) - wanted);
        if (away >= distance)
            continue;
        for (const char *type : {".svg", ".png"}) {
            const QString file = pack + QLatin1Char('/') + folder + QLatin1String("/folder") + QLatin1String(type);
            if (!QFileInfo(file).isFile())
                continue;
            best = QUrl::fromLocalFile(file);
            distance = away;
            break;
        }
    }
    return best;
}

QUrl IconPacks::downloadsFolder() const
{
    return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DownloadLocation));
}

QVariantList IconPacks::packs() const
{
    const QString now = current();
    QVariantList list;
    bool found = false;
    const QStringList folders = QDir(iconsHome()).entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    for (const QString &id : folders) {
        const QString path = iconsHome() + QLatin1Char('/') + id;
        if (!isPack(path))
            continue;
        const KConfig index(path + QLatin1Char('/') + indexName, KConfig::SimpleConfig);
        found = found || id == now;
        list << QVariantMap{{QStringLiteral("id"), id},
                            {QStringLiteral("name"), index.group(QStringLiteral("Icon Theme")).readEntry("Name", id)},
                            {QStringLiteral("current"), id == now},
                            {QStringLiteral("picture"), folderPicture(path, index)}};
    }
    list.prepend(QVariantMap{{QStringLiteral("id"), QString()}, {QStringLiteral("name"), QString()}, {QStringLiteral("current"), !found}});
    return list;
}

void IconPacks::add(const QUrl &file)
{
    if (m_busy)
        return;
    if (!file.isLocalFile()) {
        Q_EMIT failed(QStringLiteral("read"));
        return;
    }
    m_busy = true;
    Q_EMIT busyChanged();
    // thousands of small files: the page goes on meanwhile
    QThreadPool::globalInstance()->start([self = QPointer<IconPacks>(this), app = QPointer<QObject>(qApp), file, home = iconsHome()] {
        QString why;
        const QStringList names = install(file.toLocalFile(), home, &why, Limits());
        if (!app)
            return;
        QMetaObject::invokeMethod(app, [self, names, why] {
            if (!self)
                return;
            self->m_busy = false;
            Q_EMIT self->busyChanged();
            if (names.isEmpty()) {
                Q_EMIT self->failed(why);
                return;
            }
            // the pack in use, added again: its new files are shown
            if (names.contains(current())) {
                AppIcons::dress(current());
                AppIcons::tellApps();
            }
            Q_EMIT self->changed();
            Q_EMIT self->added(names);
        }, Qt::QueuedConnection);
    });
}

// Raye's own come in two: for dark and for light windows
static QString rayesForWindows()
{
    const QColor window = KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("Colors:Window")).readEntry("BackgroundNormal", QColor(0x14, 0x13, 0x18));
    return window.lightness() < 128 ? rayeDark : rayeLight;
}

// an icon that a pack does not have is Raye's, in the lines that show on
// these windows: dark lines can not be seen on dark ones
static bool fillWithRayes(const QString &pack)
{
    KConfig index(pack + QLatin1Char('/') + indexName, KConfig::SimpleConfig);
    KConfigGroup head = index.group(QStringLiteral("Icon Theme"));
    const QStringList now = head.readEntry("Inherits", QStringList());
    QStringList behind = now;
    for (const QString &name : {rayeDark, rayeLight, QStringLiteral("breeze"), QStringLiteral("breeze-dark"), QStringLiteral("hicolor")})
        behind.removeAll(name);
    behind << rayesForWindows() << QStringLiteral("hicolor");
    if (behind == now)
        return false;
    head.writeEntry("Inherits", behind);
    return index.sync();
}

void IconPacks::use(const QString &id)
{
    QString theme = id;
    if (id.isEmpty()) {
        theme = rayesForWindows();
    } else if (!AppIcons::isIconName(id) || !isPack(iconsHome() + QLatin1Char('/') + id)) {
        return;
    } else {
        // the person's own pictures go over every pack
        AppIcons::dress(id);
    }
    write(theme);
    Q_EMIT changed();
}

bool IconPacks::isRayes(const QString &theme)
{
    return theme == rayeDark || theme == rayeLight;
}

void IconPacks::refit()
{
    const QString theme = current();
    const QString pack = iconsHome() + QLatin1Char('/') + theme;
    if (AppIcons::isIconName(theme) && isPack(pack) && fillWithRayes(pack))
        write(theme);
}

void IconPacks::write(const QString &theme)
{
    if (const QString pack = iconsHome() + QLatin1Char('/') + theme; AppIcons::isIconName(theme) && isPack(pack))
        fillWithRayes(pack);
    KSharedConfigPtr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
    globals->group(QStringLiteral("Icons")).writeEntry("Theme", theme, KConfig::Notify);
    globals->sync();
    AppIcons::tellApps();
}

void IconPacks::remove(const QString &id)
{
    const QString path = iconsHome() + QLatin1Char('/') + id;
    if (!AppIcons::isIconName(id) || !isPack(path))
        return;
    if (current() == id)
        use(QString());
    // links are taken away, never what they point to
    QDir(path).removeRecursively();
    Q_EMIT changed();
}
