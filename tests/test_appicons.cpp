// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons: a picture of one's own over an app's icon, what
// a file that is no picture does, and that a reset leaves nothing behind.
#include "appicons.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QDirIterator>
#include <QFile>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestAppIcons : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home, m_system;

    QString picture(const QString &name, QSize size) const
    {
        QImage image(size, QImage::Format_ARGB32);
        image.fill(QColor(200, 30, 30));
        const QString path = m_home.filePath(name);
        return image.save(path) ? path : QString();
    }
    QStringList written() const
    {
        QStringList files;
        QDirIterator it(m_home.filePath(QStringLiteral("share")), QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext())
            files << it.next();
        return files;
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("share")).toUtf8());
        qputenv("XDG_DATA_DIRS", m_system.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        QDir().mkpath(m_home.filePath(QStringLiteral("config")));
        QDir().mkpath(m_system.filePath(QStringLiteral("icons/Raye")));
        QFile index(m_system.filePath(QStringLiteral("icons/Raye/index.theme")));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("[Icon Theme]\nName=Raye\nDirectories=apps/48,apps/scalable,places/48,../../out\n"
                    "[apps/48]\nSize=48\nContext=Applications\n[apps/scalable]\nSize=48\nContext=Applications\n"
                    "[places/48]\nSize=48\nContext=Places\n[../../out]\nSize=48\nContext=Applications\n");
    }

    void names()
    {
        QVERIFY(AppIcons::isIconName(QStringLiteral("org.raye.files")));
        for (const char *bad : {"", "../x", "/usr/x", "a/b", ".hidden", "a\nb"})
            QVERIFY2(!AppIcons::isIconName(QString::fromLatin1(bad)), bad);
    }

    void giveAndTakeBack()
    {
        AppIcons icons;
        const QString icon = QStringLiteral("org.example.app");
        const QString wide = picture(QStringLiteral("wide.png"), QSize(600, 300));
        QCOMPARE(icons.setPicture(icon, QUrl::fromLocalFile(wide)), QString());
        QCOMPARE(icons.changedCount(), 1);
        // the app folders of the theme, never another place its index names
        const QStringList files = written();
        QCOMPARE(files.size(), 3);
        QVERIFY(QFile::exists(m_home.filePath(QStringLiteral("share/icons/Raye/apps/48/org.example.app.svg"))));
        QVERIFY(QFile::exists(m_home.filePath(QStringLiteral("share/icons/Raye/apps/scalable/org.example.app.svg"))));
        // square, and see-through where the picture ends
        const QImage kept(AppIcons::folder() + QStringLiteral("/org.example.app.png"));
        QCOMPARE(kept.size(), QSize(256, 256));
        QCOMPARE(kept.pixelColor(128, 5).alpha(), 0);
        QVERIFY(kept.pixelColor(128, 128).red() > 190);

        icons.reset(icon);
        QCOMPARE(icons.changedCount(), 0);
        QVERIFY(written().isEmpty());
    }

    void otherFilesStay()
    {
        // an icon the person put there without Raye
        const QString dir = m_home.filePath(QStringLiteral("share/icons/Raye/apps/48"));
        QVERIFY(QDir().mkpath(dir));
        QFile theirs(dir + QStringLiteral("/org.example.app.svg"));
        QVERIFY(theirs.open(QIODevice::WriteOnly));
        theirs.write("<svg/>");
        theirs.close();
        AppIcons icons;
        QCOMPARE(icons.setPicture(QStringLiteral("org.example.app"), QUrl::fromLocalFile(picture(QStringLiteral("a.png"), QSize(10, 10)))), QString());
        QVERIFY(written().contains(theirs.fileName() + QStringLiteral(".raye-kept")));
        // twice: the picture from before is not taken for theirs
        QCOMPARE(icons.setPicture(QStringLiteral("org.example.app"), QUrl::fromLocalFile(picture(QStringLiteral("a.png"), QSize(10, 10)))), QString());
        icons.resetAll();
        QCOMPARE(written(), QStringList{theirs.fileName()});
        QCOMPARE(theirs.size(), 6);
        QVERIFY(theirs.remove());
    }

    void anIconInTheAccentIsDrawnAgain()
    {
        // drawn by raye-icons: not kept, and drawn anew when the picture goes
        const QString accent = m_home.filePath(QStringLiteral("share/raye/accent-icons"));
        const QString dir = m_home.filePath(QStringLiteral("share/icons/Raye/apps/48"));
        QVERIFY(QDir().mkpath(accent) && QDir().mkpath(dir));
        QFile list(accent + QStringLiteral("/files")), stamp(accent + QStringLiteral("/stamp")), drawn(dir + QStringLiteral("/org.example.app.svg"));
        QVERIFY(list.open(QIODevice::WriteOnly) && stamp.open(QIODevice::WriteOnly) && drawn.open(QIODevice::WriteOnly));
        list.write("Raye/apps/48/org.example.app.svg\n");
        stamp.write("1");
        drawn.write("<svg/>");
        list.close();
        stamp.close();
        drawn.close();
        AppIcons icons;
        QCOMPARE(icons.setPicture(QStringLiteral("org.example.app"), QUrl::fromLocalFile(picture(QStringLiteral("d.png"), QSize(10, 10)))), QString());
        QVERIFY(stamp.exists());
        icons.reset(QStringLiteral("org.example.app"));
        QCOMPARE(written(), QStringList{list.fileName()});
        QVERIFY(list.remove());
    }

    void wrongFiles()
    {
        AppIcons icons;
        const QString svg = m_home.filePath(QStringLiteral("x.png"));
        QFile f(svg);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("<svg xmlns=\"http://www.w3.org/2000/svg\"/>");
        f.close();
        const QString icon = QStringLiteral("org.example.app");
        QCOMPARE(icons.setPicture(icon, QUrl::fromLocalFile(svg)), QStringLiteral("read"));
        QCOMPARE(icons.setPicture(icon, QUrl::fromLocalFile(QStringLiteral("/dev/zero"))), QStringLiteral("read"));
        QCOMPARE(icons.setPicture(icon, QUrl(QStringLiteral("https://example.org/a.png"))), QStringLiteral("read"));
        QCOMPARE(icons.setPicture(QStringLiteral("../../x"), QUrl::fromLocalFile(picture(QStringLiteral("b.png"), QSize(9, 9)))), QStringLiteral("write"));
        QVERIFY(written().isEmpty());
    }

    void iconStyle()
    {
        const QString normal = QStringLiteral("normal"), dark = QStringLiteral("dark"), one = QStringLiteral("one"), off = QStringLiteral("off"),
                      thin = QStringLiteral("thin"), thick = QStringLiteral("thick"), automatic = QStringLiteral("auto"), accent = QStringLiteral("accent"),
                      white = QStringLiteral("white");
        const auto keys = [] {
            return KSharedConfig::openConfig(QStringLiteral("kdeglobals"))->group(QStringLiteral("Raye")).entryMap();
        };
        AppIcons icons;
        QSignalSpy changed(&icons, &AppIcons::styleChanged);
        // off as shipped, and a look at the page writes nothing
        QVERIFY(!icons.styled() && icons.rayeIcons());
        QCOMPARE(icons.colors(), normal);
        icons.setStyle(normal, off, white);
        icons.setStyle(QStringLiteral("neon"), off, automatic);
        icons.setStyle(dark, QStringLiteral("2px"), automatic);
        icons.setStyle(dark, thin, QStringLiteral("#ff0000"));
        QCOMPARE(changed.count(), 0);
        QVERIFY(keys().isEmpty());
        // one colour is a thin line in the accent, and the key it always had
        icons.setStyle(one, thin, accent);
        QCOMPARE(keys(), (QMap<QString, QString>{{QStringLiteral("OneColorIcons"), QStringLiteral("true")}}));
        QVERIFY(AppIcons().styled());
        QCOMPARE(QStringList({icons.colors(), icons.outline(), icons.outlineColor()}), QStringList({one, thin, accent}));
        QVERIFY(changed.count() >= 1);
        // every choice is read as it was made
        for (const QString &colors : {normal, dark, one}) {
            for (const QString &outline : {thin, thick}) {
                for (const QString &line : {automatic, accent, white, QStringLiteral("black")}) {
                    icons.setStyle(colors, outline, line);
                    QCOMPARE(QStringList({icons.colors(), icons.outline(), icons.outlineColor()}), QStringList({colors, outline, line}));
                }
            }
        }
        icons.setStyle(dark, off, white);
        QCOMPARE(keys(), (QMap<QString, QString>{{QStringLiteral("DarkIcons"), QStringLiteral("true")}}));
        // the list shows the drawing raye-icons noted, and only such a one
        const QString drawn = m_home.filePath(QStringLiteral("share/icons/Raye/apps/24/one.svg"));
        const QString notes = m_home.filePath(QStringLiteral("share/raye/accent-icons"));
        QVERIFY(QDir().mkpath(notes) && QDir().mkpath(m_system.filePath(QStringLiteral("applications"))));
        for (const char *name : {"one", "two"}) {
            QFile entry(m_system.filePath(QStringLiteral("applications/%1.desktop").arg(QLatin1String(name))));
            QVERIFY(entry.open(QIODevice::WriteOnly));
            entry.write(QByteArray("[Desktop Entry]\nType=Application\nExec=true\nName=") + name + "\nIcon=" + name + "\n");
        }
        QFile list(notes + QStringLiteral("/files"));
        QVERIFY(list.open(QIODevice::WriteOnly));
        list.write("Raye/apps/24/one.svg\n");
        list.close();
        const auto pictures = [] {
            QVariantMap found;
            const QVariantList apps = AppIcons().apps();
            for (const QVariant &app : apps)
                found.insert(app.toMap().value(QStringLiteral("icon")).toString(), app.toMap().value(QStringLiteral("picture")));
            return found;
        };
        QCOMPARE(pictures().value(QStringLiteral("one")).toUrl(), QUrl::fromLocalFile(drawn));
        QVERIFY(pictures().value(QStringLiteral("two")).toUrl().isEmpty());
        icons.setStyle(normal, off, automatic);
        QVERIFY(pictures().contains(QStringLiteral("one")) && pictures().value(QStringLiteral("one")).toUrl().isEmpty());
        QVERIFY(list.remove() && QDir(m_system.filePath(QStringLiteral("applications"))).removeRecursively());
        icons.setStyle(dark, thin, automatic);
        // back to normal leaves no key behind
        icons.setStyle(normal, off, automatic);
        QVERIFY(!icons.styled() && keys().isEmpty());
        KSharedConfigPtr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
        // not with a pack of icons
        globals->group(QStringLiteral("Icons")).writeEntry("Theme", QStringLiteral("Papirus"));
        QVERIFY(!icons.rayeIcons());
        globals->group(QStringLiteral("Icons")).writeEntry("Theme", QStringLiteral("Raye-Dark"));
        QVERIFY(icons.rayeIcons());
        globals->group(QStringLiteral("Icons")).deleteEntry("Theme");
    }

    void aNewThemeIsDressed()
    {
        AppIcons icons;
        QCOMPARE(icons.setPicture(QStringLiteral("org.example.app"), QUrl::fromLocalFile(picture(QStringLiteral("c.png"), QSize(64, 64)))), QString());
        QVERIFY(QDir().mkpath(m_system.filePath(QStringLiteral("icons/Pack"))));
        QFile index(m_system.filePath(QStringLiteral("icons/Pack/index.theme")));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("[Icon Theme]\nName=Pack\nDirectories=48x48/apps\n[48x48/apps]\nSize=48\nContext=Applications\n");
        index.close();
        QVERIFY(AppIcons::dress(QStringLiteral("Pack")));
        QVERIFY(QFile::exists(m_home.filePath(QStringLiteral("share/icons/Pack/48x48/apps/org.example.app.svg"))));
        icons.resetAll();
        QVERIFY(written().isEmpty());
    }
};

QTEST_MAIN(TestAppIcons)
#include "test_appicons.moc"
