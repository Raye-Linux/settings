// SPDX-License-Identifier: GPL-3.0-or-later
// The style values of a look (raye/looks/<look>/look.json, a file of the
// theme) reach the controls of Settings: accent, glossy keys, corners,
// menus. The default look reads no file, and an accent the person chose
// stays.
#include "shelllook.h"
#include "wallpaper.h"

#include <KLocalizedContext>
#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>

#include <algorithm>
#include <memory>

namespace {
const char lookFile[] = R"({
    "format": 1,
    "wallpaper": "Raye-Aurora",
    "values": { "radiusControl": 3, "radiusCard": 4, "menuRadius": 2, "menuGutter": 30, "menuItemPadding": 8, "sizeMenuItem": 24, "accent": "#2a78c8",
        "headingSize": 14, "headingWeight": 400, "rowStyle": "line", "navStyle": "plain", "switchStyle": "check", "sliderStyle": "key",
        "progressStyle": "block", "progressHeight": 14, "radioStyle": "ring", "fieldFrame": 1, "scrollStyle": "bar" },
    "day": {
        "bgBase": "#eef2f8", "headingColor": "#1f4f8f", "fillButton": "#cdccd1", "strokeCard": "#c3ccd9", "menuFill": "#f4f5f8", "menuBorder": "#969ca6",
        "menuFace": { "stops": ["#eff6fd", "#e4eefa", "#dbe8f8", "#d2e2f6"], "border": "#a5c3e4", "light": "#99ffffff", "text": "#17151c" },
        "faceRest": { "stops": ["#f6f7f9", "#eceef1", "#dcdfe4", "#d0d4da"], "border": "#757d8a", "light": "#ccffffff", "text": "#17151c" },
        "faceHover": { "stops": ["#ecf7fe", "#d8effc", "#bbe2fa", "#a9d8f3"], "border": "#3f82b5", "light": "#b3ffffff", "text": "#17151c" },
        "facePressed": { "stops": ["#d9ecf6", "#bddcee", "#93c6e2", "#76b2d4"], "border": "#2b628c", "light": "#33ffffff", "text": "#17151c" },
        "faceDefault": { "stops": ["#f1f8fd", "#dfeefa", "#c5e0f5", "#b6d6f0"], "border": "#3a7fc0", "light": "#cc9fe0fb", "text": "#17151c" },
        "faceDisabled": { "stops": ["#f4f5f6", "#f4f5f6", "#f4f5f6", "#f4f5f6"], "border": "#aeb3ba", "light": "#00ffffff", "text": "#83868d" }
    },
    "night": { "bgBase": "#1c2330", "faceRest": { "stops": ["#566277", "#465166", "#364055", "#3d485d"], "border": "#10151e", "light": "#33ffffff", "text": "#f1f0f4" } }
})";

QList<QQuickItem *> under(QQuickItem *root)
{
    QList<QQuickItem *> items;
    const auto children = root->childItems();
    for (QQuickItem *child : children)
        items << child << under(child);
    return items;
}

QColor borderColor(QObject *rectangle)
{
    return rectangle->property("border").value<QObject *>()->property("color").value<QColor>();
}
}

class TestLookValues : public QObject
{
    Q_OBJECT

    QQmlEngine *m_engine = nullptr;
    QObject *m_theme = nullptr;
    std::unique_ptr<QQuickView> m_view;

    QQuickItem *show(const QByteArray &qml)
    {
        m_view = std::make_unique<QQuickView>(m_engine, nullptr);
        m_view->resize(700, 400);
        auto *component = new QQmlComponent(m_engine, m_view.get());
        component->setData("import QtQuick\nimport org.raye.settings\n" + qml, QUrl::fromLocalFile(QStringLiteral(SOURCE_DIR "/tests/look.qml")));
        auto *root = qobject_cast<QQuickItem *>(component->create());
        if (!root) {
            qWarning() << component->errors();
            return nullptr;
        }
        m_view->setContent(QUrl(), component, root);
        m_view->show();
        return QTest::qWaitForWindowExposed(m_view.get()) ? root : nullptr;
    }

    // the glossy keys drawn under an item
    static QList<QQuickItem *> keys(QQuickItem *root)
    {
        QList<QQuickItem *> found;
        for (QQuickItem *item : under(root))
            if (item->property("face").isValid() && item->property("gradient").isValid() && item->isVisible())
                found << item;
        return found;
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("raye-settings");
        m_engine = new QQmlEngine(this);
        m_engine->rootContext()->setContextObject(new KLocalizedContext(m_engine));
        m_theme = m_engine->singletonInstance<QObject *>("org.raye.settings", "Theme");
        QVERIFY(m_theme);
        m_theme->setProperty("motionFactor", 0);
        m_theme->setProperty("forceMode", QStringLiteral("day"));
    }

    void cleanup()
    {
        m_view.reset();
        m_theme->setProperty("forceLook", QString());
    }

    void theDefaultLookReadsNoFile()
    {
        ShellLook look;
        QVERIFY(look.values(QStringLiteral("windows11"), false).isEmpty());
        QVERIFY(look.values(QStringLiteral("anything"), true).isEmpty());
        m_theme->setProperty("forceLook", QStringLiteral("windows11"));
        QVERIFY(!m_theme->property("glossy").toBool());
        QCOMPARE(m_theme->property("accent").value<QColor>(), QColor(0x7b, 0x3c, 0xff));
        QCOMPARE(m_theme->property("radiusCard").toReal(), 6.0);
        QCOMPARE(m_theme->property("menuRadius").toReal(), 8.0);
        QCOMPARE(m_theme->property("cardBorder").value<QColor>(), QColor(QStringLiteral("#1217151c")));
    }

    void theValuesOfTheLook()
    {
        ShellLook look;
        QCOMPARE(look.values(QStringLiteral("windows7"), true).value(QStringLiteral("bgBase")).toString(), QStringLiteral("#1c2330"));
        QCOMPARE(m_theme->property("look").toString(), QStringLiteral("windows7"));
        QVERIFY(m_theme->property("glossy").toBool());
        QCOMPARE(m_theme->property("accent").value<QColor>(), QColor(0x2a, 0x78, 0xc8));
        QCOMPARE(m_theme->property("backdropSolid").value<QColor>(), QColor(0xee, 0xf2, 0xf8));
        QCOMPARE(m_theme->property("flyout").value<QColor>(), QColor(0xf4, 0xf5, 0xf8));
        QCOMPARE(m_theme->property("popupItemHeight").toInt(), 24);
    }

    void buttonsAndCards()
    {
        QQuickItem *root = show("Item { width: 700; height: 400\n"
                                " Button { objectName: \"plain\"; x: 40; y: 20; text: \"Open\" }\n"
                                " Button { objectName: \"main\"; x: 240; y: 20; accent: true; text: \"Save\" }\n"
                                " Button { objectName: \"off\"; x: 440; y: 20; enabled: false; text: \"No\" }\n"
                                " Card { objectName: \"card\"; x: 40; y: 80; width: 500; title: \"Sound\" } }");
        QVERIFY(root);
        const auto one = [root](const char *name) {
            const auto found = keys(root->findChild<QQuickItem *>(QLatin1String(name)));
            return found.size() == 1 ? found.first() : nullptr;
        };
        QVERIFY(one("plain") && one("main") && one("off"));
        QCOMPARE(borderColor(one("plain")), QColor(0x75, 0x7d, 0x8a));
        QCOMPARE(borderColor(one("main")), QColor(0x3a, 0x7f, 0xc0));
        QCOMPARE(borderColor(one("off")), QColor(0xae, 0xb3, 0xba));
        const qreal height = root->findChild<QQuickItem *>(QStringLiteral("plain"))->height();
        const qreal width = root->findChild<QQuickItem *>(QStringLiteral("plain"))->width();
        QQuickItem *fill = root->findChild<QQuickItem *>(QStringLiteral("cardFill"));
        QVERIFY(fill);
        QCOMPARE(fill->property("radius").toReal(), 4.0);

        // the default look has no key, and the buttons keep their size
        m_theme->setProperty("forceLook", QStringLiteral("windows11"));
        QTRY_VERIFY(keys(root).isEmpty());
        QCOMPARE(root->findChild<QQuickItem *>(QStringLiteral("plain"))->height(), height);
        QCOMPARE(root->findChild<QQuickItem *>(QStringLiteral("plain"))->width(), width);
    }

    // how the parts are drawn is in the file too, and the default look has its own
    void howThePartsAreDrawn()
    {
        QQuickItem *root = show("Item { width: 700; height: 400\n"
                                " ToggleSwitch { objectName: \"switch\"; x: 40; y: 20; checked: true }\n"
                                " Slider { objectName: \"slider\"; x: 140; y: 20; value: 0.5 }\n"
                                " ProgressBar { objectName: \"progress\"; x: 440; y: 20; width: 200; value: 0.5 }\n"
                                " SearchField { objectName: \"search\"; x: 20; y: 80 }\n"
                                " Card { objectName: \"card\"; x: 40; y: 180; width: 500; title: \"Sound\" } }");
        QVERIFY(root);
        const auto item = [root](const char *name) { return root->findChild<QQuickItem *>(QLatin1String(name)); };
        const auto drawn = [root](const char *name) {
            const auto all = under(root);
            return std::any_of(all.begin(), all.end(), [name](QQuickItem *i) { return i->objectName() == QLatin1String(name) && i->isVisible(); });
        };
        const auto searchRadius = [&item] { return item("searchFrame")->property("radius").toReal(); };
        const auto cardLine = [&item] { return item("cardFill")->property("border").value<QObject *>()->property("width").toReal(); };
        QVERIFY(item("switch") && item("slider") && item("progress") && item("searchFrame") && item("cardFill"));
        const QSizeF switchSize = item("switch")->size(), sliderSize = item("slider")->size(), searchSize = item("search")->size();
        QVERIFY(drawn("checkBox"));
        QVERIFY(drawn("sliderKey"));
        QCOMPARE(item("progress")->height(), 14.0);
        QCOMPARE(searchRadius(), 3.0);
        QCOMPARE(cardLine(), 0.0);
        QCOMPARE(m_theme->property("headingColor").value<QColor>(), QColor(0x1f, 0x4f, 0x8f));
        QCOMPARE(m_theme->property("heading").value<QFont>().pointSizeF(), 14.0);

        // buttons have their own fill, fields and boxes stay as light as the page
        QCOMPARE(m_theme->property("button").value<QColor>(), QColor(0xcd, 0xcc, 0xd1));
        QVERIFY(m_theme->property("control") != m_theme->property("button"));
        QCOMPARE(item("searchFrame")->property("color"), m_theme->property("inputActive"));

        // at night the edge of a key is near black: a check box has a line one can see
        const auto boxLine = [root] {
            const auto all = under(root);
            const auto box = std::find_if(all.begin(), all.end(), [](QQuickItem *i) { return i->objectName() == QLatin1String("checkBox"); });
            return box == all.end() ? QColor() : borderColor(*box);
        };
        QCOMPARE(boxLine(), QColor(0x75, 0x7d, 0x8a));
        m_theme->setProperty("forceMode", QStringLiteral("night"));
        QTRY_COMPARE(boxLine(), m_theme->property("strokeStrong").value<QColor>());
        m_theme->setProperty("forceMode", QStringLiteral("day"));

        // Raye's own: a pill, a round handle, a thin line, cards; everything keeps its place
        m_theme->setProperty("forceLook", QStringLiteral("windows11"));
        QTRY_VERIFY(!drawn("checkBox") && !drawn("sliderKey"));
        QCOMPARE(item("progress")->height(), 3.0);
        QCOMPARE(searchRadius(), 24.0);
        QCOMPARE(cardLine(), 1.0);
        QCOMPARE(m_theme->property("headingColor"), m_theme->property("text"));
        QCOMPARE(m_theme->property("button"), m_theme->property("control"));
        QCOMPARE(m_theme->property("heading").value<QFont>(), m_theme->property("title").value<QFont>());
        QCOMPARE(item("switch")->size(), switchSize);
        QCOMPARE(item("slider")->size(), sliderSize);
        QCOMPARE(item("search")->size(), searchSize);
    }

    // the desktop picture changes with the look, but not one the person chose
    void thePictureFollowsTheLook_data()
    {
        QTest::addColumn<QString>("image");
        QTest::addColumn<QString>("to");
        QTest::addColumn<QString>("shown");
        const QString walls = QDir(qEnvironmentVariable("XDG_DATA_HOME")).filePath(QStringLiteral("wallpapers/"));
        QTest::newRow("nothing yet") << QString() << QStringLiteral("windows7") << walls + QStringLiteral("Raye-Aurora");
        QTest::newRow("a name") << QStringLiteral("Raye") << QStringLiteral("windows7") << walls + QStringLiteral("Raye-Aurora");
        QTest::newRow("Raye's own") << walls + QStringLiteral("Raye-Lumen/contents/images/a.jpg") << QStringLiteral("windows7") << walls + QStringLiteral("Raye-Aurora");
        QTest::newRow("back") << QStringLiteral("file://") + walls + QStringLiteral("Raye-Aurora/") << QStringLiteral("windows11") << walls + QStringLiteral("Raye");
        QTest::newRow("their own") << walls + QStringLiteral("cat.jpg") << QStringLiteral("windows7") << walls + QStringLiteral("cat.jpg");
    }
    void thePictureFollowsTheLook()
    {
        QFETCH(QString, image);
        QFETCH(QString, to);
        QFETCH(QString, shown);
        const QDir data(qEnvironmentVariable("XDG_DATA_HOME"));
        for (const char *name : {"Raye", "Raye-Lumen", "Raye-Aurora"})
            QVERIFY(data.mkpath(QStringLiteral("wallpapers/") + QLatin1String(name)));
        QFile applets(qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/plasma-org.kde.plasma.desktop-appletsrc"));
        QVERIFY(applets.open(QIODevice::WriteOnly | QIODevice::Truncate));
        applets.write("[Containments][1]\nformfactor=0\nlastScreen=0\nwallpaperplugin=org.kde.image\n\n"
                      "[Containments][1][Wallpaper][org.kde.image][General]\nImage=" + image.toUtf8() + "\n");
        applets.close();
        BackgroundSettings background;
        const QString from = to == QLatin1String("windows7") ? QStringLiteral("windows11") : QStringLiteral("windows7");
        background.followLook(from, to, true);
        QCOMPARE(QDir::cleanPath(background.image().toLocalFile()), shown);
    }

    // main() leaves the accent to the look; then the person chooses one
    void aChosenAccentStays()
    {
        QFile shellrc(qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/rayeshellrc"));
        QVERIFY(shellrc.open(QIODevice::WriteOnly));
        shellrc.write("[Appearance]\nLook=windows7\nAccentChosen=true\n");
        shellrc.close();
        KSharedConfig::openConfig(QStringLiteral("rayeshellrc"))->reparseConfiguration();
        ShellLook look;
        QVERIFY(look.accentChosen());
    }
};

int main(int argc, char **argv)
{
    QTemporaryDir home;
    if (!home.isValid())
        return 1;
    const QDir dir(home.path());
    dir.mkpath(QStringLiteral("data/raye/looks/windows7"));
    dir.mkpath(QStringLiteral("config"));
    qputenv("XDG_CONFIG_HOME", QFile::encodeName(dir.filePath(QStringLiteral("config"))));
    qputenv("XDG_DATA_HOME", QFile::encodeName(dir.filePath(QStringLiteral("data"))));
    QFile look(dir.filePath(QStringLiteral("data/raye/looks/windows7/look.json")));
    QFile shellrc(dir.filePath(QStringLiteral("config/rayeshellrc")));
    if (!look.open(QIODevice::WriteOnly) || look.write(lookFile) < 0 || !shellrc.open(QIODevice::WriteOnly)
        || shellrc.write("[Appearance]\nLook=windows7\n") < 0)
        return 1;
    look.close();
    shellrc.close();
    QGuiApplication app(argc, argv);
    TestLookValues test;
    return QTest::qExec(&test, argc, argv);
}

#include "test_look_values.moc"
