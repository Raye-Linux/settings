// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Shapes and My look: what is written, undone, reset,
// saved and shared, and what a look file from somebody else can not do.
#include "appearance.h"
#include "lookstore.h"
#include "mylook.h"
#include "shapes.h"

#include <KConfigGroup>
#include <KSharedConfig>
#include <QBuffer>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScopedValueRollback>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

class TestMyLook : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;
    QString m_config;

    KConfigGroup shapes() const
    {
        KSharedConfigPtr c = KSharedConfig::openConfig(QStringLiteral("rayeshellrc"));
        c->reparseConfiguration();
        return c->group(QStringLiteral("Shapes"));
    }

    QString writeLook(const QJsonObject &look) const
    {
        const QString path = m_home.filePath(QStringLiteral("given.rayelook"));
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return {};
        f.write(QJsonDocument(look).toJson());
        return path;
    }

    static QJsonObject base(const QJsonObject &values)
    {
        return {{QStringLiteral("kind"), QStringLiteral("raye-look")}, {QStringLiteral("format"), 1},
                {QStringLiteral("name"), QStringLiteral("Given")}, {QStringLiteral("values"), values}};
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        m_config = m_home.filePath(QStringLiteral("config"));
        QVERIFY(QDir().mkpath(m_config));
        QVERIFY(QDir().mkpath(m_home.filePath(QStringLiteral("data"))));
        qputenv("XDG_CONFIG_HOME", m_config.toLocal8Bit());
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("data")).toLocal8Bit());
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
    }

    void init()
    {
        LookStore::write({});
    }

    void shapesAreWrittenOnlyWhenChosen()
    {
        ShapesSettings s;
        QCOMPARE(s.corners(), 100);
        QVERIFY(!s.ownCorners());
        QVERIFY(!s.ownOpacity());
        QCOMPARE(s.density(), QStringLiteral("normal"));
        s.setCorners(500);
        QCOMPARE(s.corners(), 200);
        s.setOpacity(1);
        QCOMPARE(s.opacity(), 30);
        s.setDensity(QStringLiteral("huge"));
        QCOMPARE(s.density(), QStringLiteral("normal"));
        s.setDensity(QStringLiteral("compact"));
        QCOMPARE(shapes().readEntry("Density"), QStringLiteral("compact"));
        s.setDensity(QStringLiteral("normal"));
        QVERIFY(!shapes().hasKey("Density"));
        s.setAnimationFactor(qQNaN());
        QCOMPARE(s.animationFactor(), 1.0);
        s.setAnimationFactor(0.6);
        QCOMPARE(s.animationFactor(), 0.6);
    }

    void undoAndResetWorkOnOnePart()
    {
        ShapesSettings s;
        MyLook look;
        LookStore::write({{QStringLiteral("rayeshellrc/Clock/ShowSeconds"), QStringLiteral("true")}}, QStringLiteral("taskbar"));
        QVERIFY(!look.undo(QStringLiteral("shapes")));
        // a drag is one step, however slow this computer is
        const QScopedValueRollback<int> patient(MyLook::oneStep, 60000);
        for (int v : {120, 150, 175}) {
            look.remember(QStringLiteral("shapes"));
            s.setCorners(v);
        }
        QVERIFY(look.undoable().contains(QLatin1String("shapes")));
        QVERIFY(look.undo(QStringLiteral("shapes")));
        QVERIFY(!shapes().hasKey("Corners"));
        QVERIFY(!look.undo(QStringLiteral("shapes")));

        s.setCorners(50);
        QVERIFY(look.customized().contains(QLatin1String("shapes")));
        QVERIFY(look.reset(QStringLiteral("shapes")));
        QVERIFY(!shapes().hasKey("Corners"));
        QVERIFY(look.undo(QStringLiteral("shapes")));
        QCOMPARE(shapes().readEntry("Corners", -1), 50);
        // the other page was never touched
        QCOMPARE(LookStore::read(QStringLiteral("taskbar")).size(), 1);
        QVERIFY(!look.reset(QStringLiteral("nonsense")));
    }

    void onlyKnownValuesAreEverWritten()
    {
        QVERIFY(LookStore::isAllowed(QStringLiteral("rayeshellrc/Shapes/Corners"), QStringLiteral("0")));
        for (const auto &[id, value] : std::initializer_list<std::pair<const char *, const char *>>{
                 {"rayeshellrc/Shapes/Corners", "201"},
                 {"rayeshellrc/Shapes/Corners", "1; rm"},
                 {"rayeshellrc/Taskbar/Pinned", "evil.desktop"},
                 {"../../.bashrc/a/b", "x"},
                 {"kdeglobals/KDE/AnimationDurationFactor", "nan"},
                 {"kdeglobals/KDE/AnimationDurationFactor", "inf"},
                 {"kdeglobals/Icons/Theme", "../../x"},
                 {"kdeglobals/Icons/Theme", "a\nb"},
                 {"kwinrc/org.kde.kdecoration2/ButtonsOnRight", "XX"},
                 {"rayeshellrc/Start/Folders", "files,files"},
                 {"rayeshellrc/Start/Folders", "files,/etc"}})
            QVERIFY2(!LookStore::isAllowed(QString::fromLatin1(id), QString::fromLatin1(value)), id);
    }

    // the icons of a look from another PC may not be here: Raye's own stay
    void iconsThatAreNotHere()
    {
        const QString key = QStringLiteral("kdeglobals/Icons/Theme");
        LookStore::write({{key, QStringLiteral("Greens")}});
        QVERIFY(LookStore::read(QStringLiteral("icons")).isEmpty());
        const QString folder = m_home.filePath(QStringLiteral("data/icons/Greens"));
        QVERIFY(QDir().mkpath(folder));
        QFile index(folder + QStringLiteral("/index.theme"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write("[Icon Theme]\nName=Greens\n");
        index.close();
        LookStore::write({{key, QStringLiteral("Greens")}});
        QCOMPARE(LookStore::read(QStringLiteral("icons")).value(key), QStringLiteral("Greens"));
    }

    void aWindowKeepsItsCloseButton()
    {
        const QString left = QStringLiteral("kwinrc/org.kde.kdecoration2/ButtonsOnLeft"), right = QStringLiteral("kwinrc/org.kde.kdecoration2/ButtonsOnRight");
        QCOMPARE(LookStore::checked({{left, QStringLiteral("XIA")}, {right, QString()}}).size(), 2);
        QCOMPARE(LookStore::checked({{left, QStringLiteral("M")}}).size(), 1);
        QVERIFY(LookStore::checked({{left, QStringLiteral("I")}, {right, QStringLiteral("A")}}).isEmpty());
        QVERIFY(LookStore::checked({{left, QStringLiteral("X")}, {right, QStringLiteral("X")}}).isEmpty());
    }

    // whether the accent is the person's own belongs to the look as well
    void aChosenAccentIsPartOfTheLook()
    {
        const QString key = QStringLiteral("rayeshellrc/Appearance/AccentChosen");
        MyLook look;
        AppearanceSettings::setAccentChosen(false);
        const QString plain = look.save(QStringLiteral("Plain"));
        AppearanceSettings().setAccentColor(QColor(QStringLiteral("#2672d9")));
        QCOMPARE(LookStore::read().value(key), QStringLiteral("true"));
        const QString own = look.save(QStringLiteral("Own"));
        QVERIFY(look.apply(plain));
        QVERIFY(!LookStore::read().contains(key));
        QVERIFY(look.apply(own));
        QCOMPARE(LookStore::read().value(key), QStringLiteral("true"));
        QVERIFY(look.resetAll());
        QVERIFY(!LookStore::read().contains(key));
        QVERIFY(look.undo(QString()));
        QCOMPARE(LookStore::read().value(key), QStringLiteral("true"));
        AppearanceSettings::setAccentChosen(false);
        QVERIFY(look.remove(plain));
        QVERIFY(look.remove(own));
    }

    void savedLooksComeBack()
    {
        ShapesSettings s;
        MyLook look;
        s.setCorners(25);
        QVERIFY(look.save(QStringLiteral("  ")).isEmpty());
        const QString id = look.save(QStringLiteral("Evening"));
        QVERIFY(!id.isEmpty());
        QCOMPARE(look.looks().size(), 1);
        s.setCorners(150);
        s.setDensity(QStringLiteral("roomy"));
        QVERIFY(look.apply(id));
        // exactly the saved look: what it does not have goes away
        QCOMPARE(shapes().readEntry("Corners", -1), 25);
        QVERIFY(!shapes().hasKey("Density"));
        QVERIFY(look.undo(QString()));
        QCOMPARE(shapes().readEntry("Corners", -1), 150);

        QVERIFY(look.rename(id, QStringLiteral("Night")));
        QCOMPARE(look.looks().first().toMap().value(QStringLiteral("name")).toString(), QStringLiteral("Night"));
        // another program looking at the folder, or a made-up id
        QVERIFY(!look.remove(QStringLiteral("../..")));
        QVERIFY(!look.apply(QStringLiteral("..")));

        const QString file = m_home.filePath(QStringLiteral("shared.rayelook"));
        QVERIFY(look.exportTo(id, QUrl::fromLocalFile(file), true));
        QVERIFY(look.remove(id));
        QVERIFY(look.looks().isEmpty());
        const QString again = look.importFrom(QUrl::fromLocalFile(file));
        QVERIFY2(!again.isEmpty(), qPrintable(look.error()));
        QVERIFY(look.apply(again));
        QCOMPARE(shapes().readEntry("Corners", -1), 25);
        QVERIFY(look.remove(again));
    }

    void aStrangeFileSetsNothingElse()
    {
        MyLook look;
        QJsonObject given = base({{QStringLiteral("rayeshellrc/Shapes/Corners"), QStringLiteral("75")},
                                  {QStringLiteral("rayeshellrc/Shapes/Opacity"), QStringLiteral("5")},
                                  {QStringLiteral("rayeshellrc/Shapes/Density"), 4},
                                  {QStringLiteral("kdeglobals/General/TerminalApplication"), QStringLiteral("evil")},
                                  {QStringLiteral("../x/y/z"), QStringLiteral("1")}});
        given.insert(QStringLiteral("name"), QString(QStringLiteral("a\u202eb\n<img src=x>c") + QString(300, QLatin1Char('x'))));
        given.insert(QStringLiteral("wallpaper"), QStringLiteral("../../etc"));
        given.insert(QStringLiteral("accent"), QStringLiteral("red;"));
        given.insert(QStringLiteral("extra"), QStringLiteral("dropped"));
        const QString id = look.importFrom(QUrl::fromLocalFile(writeLook(given)));
        QVERIFY(!id.isEmpty());
        QFile kept(MyLook::folder() + QLatin1Char('/') + id + QStringLiteral("/look.json"));
        QVERIFY(kept.open(QIODevice::ReadOnly));
        const QJsonObject stored = QJsonDocument::fromJson(kept.readAll()).object();
        QCOMPARE(stored.value(QStringLiteral("values")).toObject().keys(), QStringList{QStringLiteral("rayeshellrc/Shapes/Corners")});
        for (const char *gone : {"wallpaper", "accent", "extra", "picture"})
            QVERIFY2(!stored.contains(QLatin1String(gone)), gone);
        const QString name = stored.value(QStringLiteral("name")).toString();
        QVERIFY(name.size() <= 60 && name.startsWith(QLatin1String("abimg src=x")) && !name.contains(QLatin1Char('<')) && !name.contains(QLatin1Char('\n')));
        // adding a look does not use it
        QVERIFY(!shapes().hasKey("Corners"));
        QVERIFY(look.remove(id));
    }

    void damagedFilesAreRefused()
    {
        MyLook look;
        QVERIFY(look.importFrom(QUrl::fromLocalFile(QStringLiteral("/dev/zero"))).isEmpty());
        QCOMPARE(look.error(), QStringLiteral("read"));
        QVERIFY(look.importFrom(QUrl(QStringLiteral("https://example.org/a.rayelook"))).isEmpty());
        QVERIFY(look.importFrom(QUrl::fromLocalFile(writeLook({{QStringLiteral("kind"), QStringLiteral("other")}}))).isEmpty());
        QCOMPARE(look.error(), QStringLiteral("format"));

        QFile large(m_home.filePath(QStringLiteral("large.rayelook")));
        QVERIFY(large.open(QIODevice::WriteOnly));
        QVERIFY(large.resize(MyLook::maxFileSize + 1));
        large.close();
        QVERIFY(look.importFrom(QUrl::fromLocalFile(large.fileName())).isEmpty());
        QCOMPARE(look.error(), QStringLiteral("size"));

        // a picture that is none, and one of a kind that can hold code
        for (const QByteArray &bytes : {QByteArray("not a picture"), QByteArray("<svg xmlns='http://www.w3.org/2000/svg' width='9' height='9'/>")}) {
            QJsonObject given = base({});
            given.insert(QStringLiteral("picture"), QString::fromLatin1(bytes.toBase64()));
            QVERIFY(look.importFrom(QUrl::fromLocalFile(writeLook(given))).isEmpty());
            QCOMPARE(look.error(), QStringLiteral("format"));
        }
        QVERIFY(look.looks().isEmpty());
    }

    void aPictureIsDrawnAgain()
    {
        QImage image(5000, 100, QImage::Format_ARGB32);
        image.fill(Qt::red);
        image.setText(QStringLiteral("Comment"), QStringLiteral("where I live"));
        QByteArray png;
        QBuffer buffer(&png);
        QVERIFY(buffer.open(QIODevice::WriteOnly) && image.save(&buffer, "PNG"));
        const QImage decoded = MyLook::decodePicture(png);
        QCOMPARE(decoded.width(), 3840);

        QJsonObject given = base({});
        given.insert(QStringLiteral("picture"), QString::fromLatin1(png.toBase64()));
        MyLook look;
        const QString id = look.importFrom(QUrl::fromLocalFile(writeLook(given)));
        QVERIFY(!id.isEmpty());
        QFile stored(MyLook::folder() + QLatin1Char('/') + id + QStringLiteral("/background.jpg"));
        QVERIFY(stored.open(QIODevice::ReadOnly));
        const QByteArray bytes = stored.readAll();
        QVERIFY(bytes.startsWith("\xff\xd8"));
        QVERIFY(!bytes.contains("where I live"));
        QVERIFY(look.remove(id));
        QVERIFY(!QFileInfo::exists(stored.fileName()));
    }

    void fileNames()
    {
        QCOMPARE(MyLook::fileNameFor(QStringLiteral("../a/b")), QStringLiteral("-a-b.rayelook"));
        QCOMPARE(MyLook::fileNameFor(QString()), QStringLiteral("Raye.rayelook"));
    }
};

QTEST_MAIN(TestMyLook)
#include "test_mylook.moc"
