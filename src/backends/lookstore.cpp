// SPDX-License-Identifier: GPL-3.0-or-later
#include "lookstore.h"

#include "shelllook.h"

#include "performance.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCall>
#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStandardPaths>

#include <algorithm>
#include <memory>

namespace
{
enum class Kind {
    Words, // one of the words of allowed
    Bool,
    Int, // from,to
    Real, // from,to
    WordList, // comma separated words of allowed, each once at most
    Name, // the name of an installed theme
    Buttons, // title bar buttons, KWin's letters
    Color, // r,g,b as KConfig writes it, or #rrggbb
};

struct Key {
    const char *part;
    const char *file;
    const char *group;
    const char *key;
    Kind kind;
    const char *allowed = "";
};

constexpr Key Table[] = {
    {"look", "rayeshellrc", "Appearance", "Look", Kind::Words, "windows11,windows10,windows7,retro"},

    {"colors", "kdeglobals", "Raye", "TransparencyEffects", Kind::Bool},
    {"colors", "kdeglobals", "Raye", "IconsFollowAccent", Kind::Bool},
    {"colors", "rayeshellrc", "Appearance", "AccentChosen", Kind::Bool},

    {"shapes", "rayeshellrc", "Shapes", "Corners", Kind::Int, "0,200"},
    {"shapes", "rayeshellrc", "Shapes", "Opacity", Kind::Int, "30,100"},
    {"shapes", "rayeshellrc", "Shapes", "Density", Kind::Words, "compact,normal,roomy"},
    {"shapes", "kdeglobals", "KDE", "AnimationDurationFactor", Kind::Real, "0,4"},

    {"taskbar", "rayeshellrc", "Taskbar", "Style", Kind::Words, "auto,attached,floating"},
    {"taskbar", "rayeshellrc", "Taskbar", "Order", Kind::WordList, "start,apps,tray,quick,clock"},
    {"taskbar", "rayeshellrc", "Taskbar", "Logo", Kind::Words, "eye,triangle,dots,ring,star"},
    {"taskbar", "rayeshellrc", "Taskbar", "AlignIcons", Kind::Words, "auto,center,left"},
    {"taskbar", "rayeshellrc", "Taskbar", "IconSize", Kind::Int, "16,40"},
    {"taskbar", "rayeshellrc", "Taskbar", "BarHeight", Kind::Int, "40,72"},
    {"taskbar", "rayeshellrc", "Taskbar", "Position", Kind::Words, "bottom,top,left,right"},
    {"taskbar", "rayeshellrc", "Taskbar", "Search", Kind::Words, "auto,box,iconlabel,icon,hidden"},
    {"taskbar", "rayeshellrc", "Taskbar", "TaskView", Kind::Words, "auto,true,false"},
    {"taskbar", "rayeshellrc", "Taskbar", "Bell", Kind::Words, "auto,true,false"},
    {"taskbar", "rayeshellrc", "Taskbar", "AutoHide", Kind::Bool},
    {"taskbar", "rayeshellrc", "Taskbar", "Badges", Kind::Bool},
    {"taskbar", "rayeshellrc", "Taskbar", "BatteryPercent", Kind::Bool},
    {"taskbar", "rayeshellrc", "Taskbar", "ShowDesktopCorner", Kind::Bool},
    {"taskbar", "rayeshellrc", "Taskbar", "Combine", Kind::Words, "always,full,never"},
    {"taskbar", "rayeshellrc", "Taskbar", "SmallButtons", Kind::Words, "never,always,full"},
    {"taskbar", "rayeshellrc", "Clock", "ShowSeconds", Kind::Bool},
    {"taskbar", "rayeshellrc", "Clock", "ShowDate", Kind::Bool},
    {"taskbar", "rayeshellrc", "Clock", "Use24h", Kind::Words, "auto,true,false"},
    {"taskbar", "rayeshellrc", "Clock", "DateFormat", Kind::Words, "short,weekday,medium,long,iso"},
    {"taskbar", "rayeshellrc", "Clock", "Lines", Kind::Words, "two,one"},
    {"taskbar", "rayeshellrc", "Clock", "FocusTimer", Kind::Words, "auto,true,false"},

    {"start", "rayeshellrc", "Start", "Style", Kind::Words, "auto,grid,tiles,columns"},
    {"start", "rayeshellrc", "Start", "Size", Kind::Words, "small,normal,large"},
    {"start", "rayeshellrc", "Start", "Sections", Kind::WordList, "pinned,recommended"},
    {"start", "rayeshellrc", "Start", "Layout", Kind::Words, "default,pins,recommendations"},
    {"start", "rayeshellrc", "Start", "IconSize", Kind::Words, "normal,large"},
    {"start", "rayeshellrc", "Start", "RecentApps", Kind::Bool},
    {"start", "rayeshellrc", "Start", "MostUsed", Kind::Bool},
    {"start", "rayeshellrc", "Start", "Recommended", Kind::Bool},
    {"start", "rayeshellrc", "Start", "Folders", Kind::WordList, "settings,files,documents,downloads,music,pictures,videos,network,personal"},
    {"start", "rayeshellrc", "Start", "AllView", Kind::Words, "category,grid,list"},
    {"start", "rayeshellrc", "Start", "TileColumns", Kind::Words, "auto,1,2,3"},

    {"windows", "kwinrc", "org.kde.kdecoration2", "ButtonsOnLeft", Kind::Buttons},
    {"windows", "kwinrc", "org.kde.kdecoration2", "ButtonsOnRight", Kind::Buttons},
    {"windows", "rayerc", "Windeco", "ButtonStyle", Kind::Words, "auto,wide,round,dots,glass"},
    {"windows", "rayerc", "Windeco", "ButtonWidth", Kind::Int, "0,80"},
    {"windows", "rayerc", "Windeco", "ButtonHeight", Kind::Int, "0,48"},
    {"windows", "rayerc", "Windeco", "SignSize", Kind::Int, "0,20"},
    {"windows", "rayerc", "Windeco", "TitleBarHeight", Kind::Int, "0,56"},
    {"windows", "rayerc", "Windeco", "WideClose", Kind::Words, "auto,yes,no"},
    {"windows", "rayerc", "Windeco", "CloseColor", Kind::Color},
    {"windows", "rayerc", "Windeco", "OutlineWidth", Kind::Int, "0,6"},
    {"windows", "rayerc", "Windeco", "OutlineColor", Kind::Color},
    {"windows", "rayerc", "Windeco", "AccentBorder", Kind::Bool},

    {"icons", "kdeglobals", "Icons", "Theme", Kind::Name},
    {"icons", "kdeglobals", "Raye", "OneColorIcons", Kind::Bool},
    {"icons", "kdeglobals", "Raye", "DarkIcons", Kind::Bool},
    {"icons", "kdeglobals", "Raye", "IconOutline", Kind::Words, "thin,thick"},
    {"icons", "kdeglobals", "Raye", "IconOutlineColor", Kind::Words, "auto,accent,white,black"},
};

QString idOf(const Key &k)
{
    return QLatin1String(k.file) + QLatin1Char('/') + QLatin1String(k.group) + QLatin1Char('/') + QLatin1String(k.key);
}

const Key *find(const QString &id)
{
    for (const Key &k : Table) {
        if (idOf(k) == id)
            return &k;
    }
    return nullptr;
}

QStringList words(const Key &k)
{
    return QString::fromLatin1(k.allowed).split(QLatin1Char(','));
}

bool passes(const Key &k, const QString &value)
{
    if (value.size() > 200)
        return false;
    bool ok = false;
    switch (k.kind) {
    case Kind::Words:
        // a look that is only a file, when it is installed here
        return words(k).contains(value) || (QLatin1String(k.key) == QLatin1String("Look") && ShellLook::normalize(value) == value);
    case Kind::Bool:
        return value == QLatin1String("true") || value == QLatin1String("false");
    case Kind::Int: {
        const int n = value.toInt(&ok);
        return ok && n >= words(k).at(0).toInt() && n <= words(k).at(1).toInt();
    }
    case Kind::Real: {
        const double n = value.toDouble(&ok);
        return ok && n >= words(k).at(0).toDouble() && n <= words(k).at(1).toDouble();
    }
    case Kind::WordList: {
        const QStringList given = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
        const QStringList known = words(k);
        return QSet<QString>(given.cbegin(), given.cend()).size() == given.size()
            && std::all_of(given.cbegin(), given.cend(), [&](const QString &w) { return known.contains(w); });
    }
    case Kind::Name: {
        static const QRegularExpression name(QStringLiteral("\\A[A-Za-z0-9][A-Za-z0-9 ._+-]{0,79}\\z"));
        return name.match(value).hasMatch() && !value.contains(QLatin1String(".."));
    }
    case Kind::Buttons: {
        // each letter once: M menu, S all desktops, H help, I A X the usual three, F B L above, below, shade, _ a space
        static const QRegularExpression letters(QStringLiteral("\\A[MSNHIAXFBL_]{0,12}\\z"));
        return letters.match(value).hasMatch() && value.count(QLatin1Char('X')) <= 1;
    }
    case Kind::Color: {
        static const QRegularExpression color(QStringLiteral("\\A(#[0-9a-fA-F]{6})?\\z"));
        return color.match(value).hasMatch();
    }
    }
    return false;
}

// The person's own files, without the system's defaults: a key that is only
// in /etc/xdg is not a choice.
class OwnFiles
{
public:
    QString value(const Key &k)
    {
        const QString file = QLatin1String(k.file);
        if (!m_files.contains(file))
            m_files.insert(file, std::make_shared<KConfig>(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QLatin1Char('/') + file,
                                                           KConfig::SimpleConfig));
        const KConfigGroup g = m_files.value(file)->group(QLatin1String(k.group));
        return g.hasKey(k.key) ? g.readEntry(k.key, QStringLiteral("")) : QString();
    }

private:
    QHash<QString, std::shared_ptr<KConfig>> m_files;
};
}

QStringList LookStore::parts()
{
    QStringList list;
    for (const Key &k : Table) {
        if (!list.contains(QLatin1String(k.part)))
            list << QLatin1String(k.part);
    }
    return list;
}

bool LookStore::isPart(const QString &part)
{
    return parts().contains(part);
}

LookStore::Values LookStore::read(const QString &part)
{
    OwnFiles own;
    Values values;
    for (const Key &k : Table) {
        if (!part.isEmpty() && part != QLatin1String(k.part))
            continue;
        const QString value = own.value(k);
        if (!value.isNull() && passes(k, value))
            values.insert(idOf(k), value);
    }
    return values;
}

LookStore::Values LookStore::checked(const Values &values)
{
    Values good;
    for (auto it = values.cbegin(); it != values.cend(); ++it) {
        if (isAllowed(it.key(), it.value()))
            good.insert(it.key(), it.value());
    }
    // a window always keeps one way to close it
    const QString left = QStringLiteral("kwinrc/org.kde.kdecoration2/ButtonsOnLeft"), right = QStringLiteral("kwinrc/org.kde.kdecoration2/ButtonsOnRight");
    const QString both = good.value(left) + good.value(right, QStringLiteral("X"));
    if (both.count(QLatin1Char('X')) != 1) {
        good.remove(left);
        good.remove(right);
    }
    return good;
}

bool LookStore::isAllowed(const QString &id, const QString &value)
{
    const Key *key = find(id);
    return key && passes(*key, value);
}

// a look from another PC can name a pack of icons that is not here
static bool hasIcons(const QString &theme)
{
    return !QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("icons/%1/index.theme").arg(theme)).isEmpty();
}

void LookStore::write(const Values &values, const QString &part)
{
    Values good = checked(values);
    const QString icons = QStringLiteral("kdeglobals/Icons/Theme");
    if (!hasIcons(good.value(icons)))
        good.remove(icons);
    OwnFiles own;
    QSet<QString> touched;
    bool transparency = false;
    for (const Key &k : Table) {
        if (!part.isEmpty() && part != QLatin1String(k.part))
            continue;
        const QString id = idOf(k);
        const QString value = good.value(id);
        const QString before = own.value(k);
        if (value == before && value.isNull() == before.isNull())
            continue;
        const QString file = QLatin1String(k.file);
        KConfigGroup g = KSharedConfig::openConfig(file)->group(QLatin1String(k.group));
        if (value.isNull())
            g.revertToDefault(k.key, KConfig::Notify);
        else
            g.writeEntry(k.key, value, KConfig::Notify);
        touched << file;
        transparency = transparency || id == QLatin1String("kdeglobals/Raye/TransparencyEffects");
    }
    for (const QString &file : std::as_const(touched))
        KSharedConfig::openConfig(file)->sync();
    // this one has a second half: the compositor's blur
    if (transparency)
        PerformanceSettings::writeTransparency(good.value(QStringLiteral("kdeglobals/Raye/TransparencyEffects"), QStringLiteral("true")) == QLatin1String("true"));
    if (!touched.isEmpty())
        tellCompositor();
}

void LookStore::tellCompositor()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    // the window borders read their file on the first, KWin its own on the second
    bus.send(QDBusMessage::createSignal(QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reloadConfig")));
    bus.asyncCall(QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"),
                                                 QStringLiteral("reconfigure")));
}
