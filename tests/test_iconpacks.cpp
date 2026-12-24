// SPDX-License-Identifier: GPL-3.0-or-later
// Icon packs from a file: a good one, and what a bad one can not do.
#include "iconpacks.h"

#include <KConfig>
#include <KConfigGroup>
#include <KSharedConfig>
#include <KTar>
#include <KZip>
#include <QColor>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QImage>
#include <QTemporaryDir>
#include <QTest>

class TestIconPacks : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home, m_system;
    const QByteArray svg = QByteArrayLiteral("<svg xmlns=\"http://www.w3.org/2000/svg\"><rect width=\"9\" height=\"9\" fill=\"url(#a)\"/></svg>");
    const QByteArray index = QByteArrayLiteral("[Icon Theme]\nName=My pack\nInherits=Papirus,../../x\nDirectories=48/apps,../../../etc,48/none\nExec=evil\n"
                                               "[48/apps]\nSize=48\nMaxSize=99999\nContext=Applications\nType=Scalable\nX-Run=evil\n");

    QString file(const QString &name) const { return m_home.filePath(name); }
    QString icons() const { return m_home.filePath(QStringLiteral("share/icons")); }
    QString install(const QString &path, IconPacks::Limits limits = {})
    {
        QString why;
        const QStringList names = IconPacks::install(path, icons(), &why, limits);
        return names.isEmpty() ? why : names.join(QLatin1Char(','));
    }
    // nothing of a pack that was refused stays behind
    bool clean() const
    {
        return QDir(icons()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot).isEmpty();
    }

private Q_SLOTS:
    void initTestCase()
    {
        qputenv("XDG_DATA_HOME", m_home.filePath(QStringLiteral("share")).toUtf8());
        qputenv("XDG_DATA_DIRS", m_system.path().toUtf8());
        qputenv("XDG_CONFIG_HOME", m_home.filePath(QStringLiteral("config")).toUtf8());
        QVERIFY(QDir().mkpath(m_system.filePath(QStringLiteral("icons/Raye"))));
    }
    void init()
    {
        QDir(icons()).removeRecursively();
        QVERIFY(QDir().mkpath(icons()));
    }

    void goodPack_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("tar.gz") << QStringLiteral("a.tar.gz");
        QTest::newRow("tar.xz") << QStringLiteral("a.tar.xz");
        QTest::newRow("tar") << QStringLiteral("a.tar");
        QTest::newRow("zip") << QStringLiteral("a.zip");
    }
    void goodPack()
    {
        QFETCH(QString, name);
        const std::unique_ptr<KArchive> a(name.endsWith(QLatin1String("zip")) ? static_cast<KArchive *>(new KZip(file(name))) : new KTar(file(name)));
        QVERIFY(a->open(QIODevice::WriteOnly));
        QVERIFY(a->writeFile(QStringLiteral("Pack/index.theme"), index));
        QVERIFY(a->writeFile(QStringLiteral("Pack/48/apps/one.svg"), svg));
        QVERIFY(a->writeFile(QStringLiteral("Pack/48/apps/run.sh"), "#!/bin/sh"));
        QVERIFY(a->writeFile(QStringLiteral("Pack/48/apps/fake.png"), "not a picture"));
        QVERIFY(a->writeFile(QStringLiteral("Pack/x.desktop"), "[Desktop Entry]\nExec=evil"));
        if (!name.endsWith(QLatin1String("zip")))
            QVERIFY(a->writeSymLink(QStringLiteral("Pack/48/apps/two.svg"), QStringLiteral("one.svg")));
        QVERIFY(a->close());

        QCOMPARE(install(file(name)), QStringLiteral("Pack"));
        const QString pack = icons() + QStringLiteral("/Pack");
        QVERIFY(IconPacks::isPack(pack));
        QCOMPARE(QDir(pack + QStringLiteral("/48/apps")).entryList({QStringLiteral("one.*"), QStringLiteral("run.*"), QStringLiteral("fake.*")}, QDir::Files),
                 QStringList{QStringLiteral("one.svg")});
        if (!name.endsWith(QLatin1String("zip")))
            QVERIFY(QFile::exists(pack + QStringLiteral("/48/apps/two.svg")));
        QVERIFY(!QFile::exists(pack + QStringLiteral("/x.desktop")));
        const KConfig written(pack + QStringLiteral("/index.theme"), KConfig::SimpleConfig);
        const KConfigGroup head = written.group(QStringLiteral("Icon Theme"));
        QCOMPARE(head.readEntry("Name"), QStringLiteral("My pack"));
        QCOMPARE(head.readEntry("Directories"), QStringLiteral("48/apps"));
        QCOMPARE(head.readEntry("Inherits"), QStringLiteral("Papirus,breeze,hicolor"));
        QVERIFY(!head.hasKey("Exec"));
        QCOMPARE(written.group(QStringLiteral("48/apps")).readEntry("MaxSize", 0), 2048);
        QVERIFY(!written.group(QStringLiteral("48/apps")).hasKey("X-Run"));
        // the same file again takes its place
        QCOMPARE(install(file(name)), QStringLiteral("Pack"));
        QCOMPARE(QDir(icons()).entryList(QDir::AllEntries | QDir::Hidden | QDir::NoDotAndDotDot), QStringList{QStringLiteral("Pack")});
    }

    void linksStayInside()
    {
        KTar a(file(QStringLiteral("links.tar")));
        QVERIFY(a.open(QIODevice::WriteOnly));
        a.writeFile(QStringLiteral("Pack/index.theme"), index);
        a.writeFile(QStringLiteral("Pack/48/apps/one.svg"), svg);
        a.writeSymLink(QStringLiteral("Pack/48/apps/abs.svg"), QStringLiteral("/etc/passwd"));
        a.writeSymLink(QStringLiteral("Pack/48/apps/up.svg"), QStringLiteral("../../../../secret"));
        a.writeSymLink(QStringLiteral("Pack/48/other"), QStringLiteral("../../Raye"));
        a.writeSymLink(QStringLiteral("Pack/48/tricky"), QStringLiteral("apps/../../.."));
        a.writeSymLink(QStringLiteral("Pack/64"), QStringLiteral("48"));
        a.writeSymLink(QStringLiteral("Pack/index.theme.svg"), QStringLiteral("48/apps/one.svg"));
        QVERIFY(a.close());
        QCOMPARE(install(file(QStringLiteral("links.tar"))), QStringLiteral("Pack"));
        const QString pack = icons() + QStringLiteral("/Pack");
        for (const char *gone : {"/48/apps/abs.svg", "/48/apps/up.svg", "/48/other", "/48/tricky"})
            QVERIFY2(!QFileInfo(pack + QLatin1String(gone)).isSymLink(), gone);
        QVERIFY(QFile::exists(pack + QStringLiteral("/64/apps/one.svg")));
    }

    void refused()
    {
        // icons of the system, and a folder of the person
        KTar own(file(QStringLiteral("raye.tar")));
        QVERIFY(own.open(QIODevice::WriteOnly));
        own.writeFile(QStringLiteral("Raye/index.theme"), index);
        own.writeFile(QStringLiteral("Raye/48/apps/one.svg"), svg);
        QVERIFY(own.close());
        QCOMPARE(install(file(QStringLiteral("raye.tar"))), QStringLiteral("taken"));
        QVERIFY(clean());

        KTar a(file(QStringLiteral("b.tar.gz")));
        QVERIFY(a.open(QIODevice::WriteOnly));
        a.writeFile(QStringLiteral("Pack/index.theme"), index);
        a.writeFile(QStringLiteral("Pack/48/apps/one.svg"), svg);
        a.writeFile(QStringLiteral("Pack/48/apps/big.svg"), QByteArray(svg + QByteArray(3000000, ' ')));
        QVERIFY(a.close());
        IconPacks::Limits small;
        small.unpacked = 1000000;
        QCOMPARE(install(file(QStringLiteral("b.tar.gz")), small), QStringLiteral("size"));
        small = {};
        small.files = 1;
        QCOMPARE(install(file(QStringLiteral("b.tar.gz")), small), QStringLiteral("size"));
        small = {};
        small.archive = 10;
        QCOMPARE(install(file(QStringLiteral("b.tar.gz")), small), QStringLiteral("size"));
        QVERIFY(clean());
        QVERIFY(QDir().mkpath(icons() + QStringLiteral("/Pack")));
        QCOMPARE(install(file(QStringLiteral("b.tar.gz"))), QStringLiteral("taken"));
        QVERIFY(QDir().rmdir(icons() + QStringLiteral("/Pack")));

        QFile junk(file(QStringLiteral("junk.zip")));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write("PK\x03\x04 nothing");
        junk.close();
        QCOMPARE(install(junk.fileName()), QStringLiteral("read"));
        QCOMPARE(install(QStringLiteral("/dev/zero")), QStringLiteral("read"));
        QVERIFY(clean());
    }

    void svgs()
    {
        QVERIFY(IconPacks::isSafeSvg(svg));
        QVERIFY(IconPacks::isSafeSvg("<svg><use xlink:href=\"#a\"/></svg>"));
        for (const char *bad : {"hello", "<svg><script/></svg>", "<svg><image href=\"file:///etc/x.png\"/></svg>", "<svg onload=\"x()\"/>",
                                "<!DOCTYPE svg [<!ENTITY a \"b\">]><svg/>", "<svg style=\"fill:url(http://x)\"/>"})
            QVERIFY2(!IconPacks::isSafeSvg(bad), bad);
    }

    void useAndRemove()
    {
        goodTar();
        QCOMPARE(install(file(QStringLiteral("c.tar"))), QStringLiteral("Pack"));
        IconPacks packs;
        QCOMPARE(packs.packs().size(), 2);
        // a card shows the folder of the pack, when it has one
        QVERIFY(packs.packs().at(1).toMap().value(QStringLiteral("picture")).toUrl().isEmpty());
        const QString folder = icons() + QStringLiteral("/Pack/48/apps/folder.svg");
        QVERIFY(QFile::copy(icons() + QStringLiteral("/Pack/48/apps/one.svg"), folder));
        QCOMPARE(packs.packs().at(1).toMap().value(QStringLiteral("picture")).toUrl(), QUrl::fromLocalFile(folder));
        QVERIFY(packs.packs().at(0).toMap().value(QStringLiteral("current")).toBool());
        packs.use(QStringLiteral("Pack"));
        QVERIFY(packs.packs().at(1).toMap().value(QStringLiteral("current")).toBool());
        // what it lacks comes from Raye's icons, those for the windows of now
        const auto behind = [this] {
            return KConfig(icons() + QStringLiteral("/Pack/index.theme"), KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).readEntry("Inherits");
        };
        QCOMPARE(behind(), QStringLiteral("Papirus,Raye-Dark,hicolor"));
        KSharedConfigPtr globals = KSharedConfig::openConfig(QStringLiteral("kdeglobals"));
        globals->group(QStringLiteral("Colors:Window")).writeEntry("BackgroundNormal", QColor(0xf5, 0xf4, 0xf7));
        packs.use(QStringLiteral("Pack"));
        QCOMPARE(behind(), QStringLiteral("Papirus,Raye,hicolor"));
        // a pack added by an older Settings had no icons of Raye behind it
        KConfig(icons() + QStringLiteral("/Pack/index.theme"), KConfig::SimpleConfig).group(QStringLiteral("Icon Theme")).writeEntry("Inherits", QStringLiteral("breeze,hicolor"));
        IconPacks::refit();
        QCOMPARE(behind(), QStringLiteral("Raye,hicolor"));
        // folders that are not packs can not be used or removed
        QVERIFY(QDir().mkpath(icons() + QStringLiteral("/mine")));
        packs.remove(QStringLiteral("mine"));
        packs.remove(QStringLiteral("../icons"));
        QVERIFY(QFile::exists(icons() + QStringLiteral("/mine")));
        packs.remove(QStringLiteral("Pack"));
        QVERIFY(!QFile::exists(icons() + QStringLiteral("/Pack")));
        QVERIFY(packs.packs().at(0).toMap().value(QStringLiteral("current")).toBool());
    }

private:
    void goodTar()
    {
        KTar a(file(QStringLiteral("c.tar")));
        QVERIFY(a.open(QIODevice::WriteOnly));
        a.writeFile(QStringLiteral("Pack/index.theme"), index);
        a.writeFile(QStringLiteral("Pack/48/apps/one.svg"), svg);
        QVERIFY(a.close());
    }
};

QTEST_MAIN(TestIconPacks)
#include "test_iconpacks.moc"
