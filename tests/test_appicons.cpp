// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons: a picture of one's own over an app's icon, what
// a file that is no picture does, and that a reset leaves nothing behind.
#include "appicons.h"

#include <QDirIterator>
#include <QFile>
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
