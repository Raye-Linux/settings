// SPDX-License-Identifier: GPL-3.0-or-later
// The accent picker of Personalization > Colors: the colours of a picture,
// codes, recent colours, the readability check, and the picker itself with
// the mouse and the keyboard.
#include "accentcolors.h"

#include <KLocalizedContext>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QImage>
#include <QPainter>
#include <QProcess>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>

// KWin's picker: answers with the number in a structure, as KWin does, or
// with what a test wants
class Dropper : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.ColorPicker")
public:
    enum Answer { Structure, Cancelled, Unknown };
    Answer answer = Structure;

public Q_SLOTS:
    void pick(const QDBusMessage &call)
    {
        call.setDelayedReply(true);
        QDBusConnection bus(QStringLiteral("kwin"));
        if (answer == Cancelled) {
            bus.send(call.createErrorReply(QStringLiteral("org.kde.kwin.ColorPicker.Error.Cancelled"), QStringLiteral("cancelled")));
        } else if (answer == Unknown) {
            bus.send(call.createReply(QStringLiteral("violet")));
        } else {
            QDBusArgument color;
            color.beginStructure();
            color << uint(0xff7b3cff);
            color.endStructure();
            bus.send(call.createReply(QVariant::fromValue(color)));
        }
    }
};

class TestAccentColors : public QObject
{
    Q_OBJECT

    QTemporaryDir m_home;
    QProcess m_bus;

    // the item on the page, not one that is hidden
    static QQuickItem *item(QQuickItem *root, const QString &name)
    {
        return root->findChild<QQuickItem *>(name);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_home.isValid());
        qputenv("XDG_CONFIG_HOME", m_home.path().toUtf8());
        m_bus.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        QVERIFY(m_bus.waitForReadyRead(10000));
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_bus.readLine().trimmed());
    }

    void codes_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<QColor>("color");
        QTest::newRow("full") << QStringLiteral("#2672d9") << QColor(0x26, 0x72, 0xd9);
        QTest::newRow("no hash, spaces") << QStringLiteral(" 2672D9 ") << QColor(0x26, 0x72, 0xd9);
        QTest::newRow("short") << QStringLiteral("#27d") << QColor(0x22, 0x77, 0xdd);
        QTest::newRow("a name") << QStringLiteral("red") << QColor();
        QTest::newRow("with alpha") << QStringLiteral("#802672d9") << QColor();
        QTest::newRow("empty") << QString() << QColor();
        QTest::newRow("line") << QStringLiteral("#2672d9\n[x]") << QColor();
    }
    void cleanupTestCase()
    {
        m_bus.kill();
        m_bus.waitForFinished();
    }

    void codes()
    {
        QFETCH(QString, text);
        QFETCH(QColor, color);
        const QColor c = AccentColors::fromText(text);
        QCOMPARE(c.isValid(), color.isValid());
        if (color.isValid())
            QCOMPARE(c.name(), color.name());
    }

    void colorsOfAPicture()
    {
        QImage picture(400, 300, QImage::Format_RGB32);
        picture.fill(QColor(0x80, 0x80, 0x80));
        QPainter p(&picture);
        p.fillRect(0, 0, 250, 300, QColor(0x20, 0x60, 0xd0));
        p.fillRect(250, 0, 80, 300, QColor(0xd0, 0x50, 0x20));
        p.end();
        const QList<QColor> colors = AccentColors::colorsOf(picture);
        QCOMPARE(colors.size(), 2);
        // the most used first, greys left out
        QVERIFY(colors.at(0).hsvHue() > 200 && colors.at(0).hsvHue() < 235);
        QVERIFY(colors.at(1).hsvHue() < 30);

        QImage grey(50, 50, QImage::Format_RGB32);
        grey.fill(Qt::gray);
        QVERIFY(AccentColors::colorsOf(grey).isEmpty());
        QVERIFY(AccentColors::colorsOf(QImage()).isEmpty());
    }

    void pictureInTheBackground()
    {
        const QString path = m_home.filePath(QStringLiteral("w.png"));
        QImage picture(800, 600, QImage::Format_RGB32);
        picture.fill(QColor(0x20, 0xa0, 0x60));
        QVERIFY(picture.save(path));
        AccentColors tools;
        QSignalSpy spy(&tools, &AccentColors::pictureColorsChanged);
        tools.setPicture(QUrl::fromLocalFile(path));
        QTRY_COMPARE(spy.count(), 1);
        QCOMPARE(tools.pictureColors().size(), 1);
        // no picture, no colours; closing the page meanwhile does no harm
        tools.setPicture(QUrl());
        QVERIFY(tools.pictureColors().isEmpty());
        {
            AccentColors gone;
            gone.setPicture(QUrl::fromLocalFile(path));
        }
        QTest::qWait(200);
    }

    void recent()
    {
        AccentColors tools;
        for (int i = 0; i < 12; ++i)
            tools.addRecent(QColor(i * 20, 10, 10));
        QCOMPARE(tools.recent().size(), int(AccentColors::recentKept));
        QCOMPARE(tools.recent().constFirst().value<QColor>(), QColor(220, 10, 10));
        // used again: first, and not twice
        tools.addRecent(QColor(160, 10, 10));
        QCOMPARE(tools.recent().size(), int(AccentColors::recentKept));
        QCOMPARE(tools.recent().constFirst().value<QColor>(), QColor(160, 10, 10));
        QCOMPARE(tools.recent().count(QVariant(QColor(160, 10, 10))), 1);
        QCOMPARE(AccentColors().recent(), tools.recent());
    }

    void readability()
    {
        const QColor navy(0x10, 0x10, 0x40), cream(0xff, 0xf6, 0xc0), blue(0x26, 0x72, 0xd9);
        QVERIFY(AccentColors::hardToSee(navy, true));
        QVERIFY(!AccentColors::hardToSee(navy, false));
        QVERIFY(AccentColors::hardToSee(cream, false));
        QVERIFY(!AccentColors::hardToSee(cream, true));
        for (const bool night : {true, false}) {
            QVERIFY(!AccentColors::hardToSee(blue, night));
            QCOMPARE(AccentColors::readable(blue, night), blue);
            for (const QColor &c : {navy, cream, QColor(Qt::black), QColor(Qt::white)})
                QVERIFY(!AccentColors::hardToSee(AccentColors::readable(c, night), night));
        }
    }

    void colorOfTheScreen()
    {
        Dropper dropper;
        QDBusConnection kwin = QDBusConnection::connectToBus(QString::fromLatin1(qgetenv("DBUS_SESSION_BUS_ADDRESS")), QStringLiteral("kwin"));
        QVERIFY(kwin.registerObject(QStringLiteral("/ColorPicker"), &dropper, QDBusConnection::ExportAllSlots));
        QVERIFY(kwin.registerService(QStringLiteral("org.kde.KWin")));

        AccentColors tools;
        QVERIFY(tools.canPickFromScreen());
        QSignalSpy picked(&tools, &AccentColors::picked);
        QSignalSpy failed(&tools, &AccentColors::pickFailed);
        const auto pick = [&](Dropper::Answer answer) {
            dropper.answer = answer;
            tools.pickFromScreen();
            return tools.picking() && QTest::qWaitFor([&] { return !tools.picking(); });
        };
        QVERIFY(pick(Dropper::Structure));
        QCOMPARE(picked.count(), 1);
        QCOMPARE(picked.first().first().value<QColor>().name(), QStringLiteral("#7b3cff"));
        // cancelled: nothing changes and nothing is said
        QVERIFY(pick(Dropper::Cancelled));
        QCOMPARE(failed.count(), 0);
        QTest::ignoreMessage(QtWarningMsg, QRegularExpression(QStringLiteral("gave no color of the screen")));
        QVERIFY(pick(Dropper::Unknown));
        QCOMPARE(failed.count(), 1);
        QCOMPARE(picked.count(), 1);

        QDBusConnection::disconnectFromBus(QStringLiteral("kwin"));
    }

    void picker()
    {
        QQmlEngine engine;
        engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
        QQuickView view(&engine, nullptr);
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.setInitialProperties({{QStringLiteral("accent"), QColor(0x26, 0x72, 0xd9)},
                                   {QStringLiteral("ready"), QVariantList{QColor(0x7b, 0x3c, 0xff), QColor(0xd6, 0x33, 0x6c)}}});
        view.resize(900, 700);
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/ColorsPicker.qml")));
        QCOMPARE(view.status(), QQuickView::Ready);
        view.show();
        view.requestActivate();
        QVERIFY(QTest::qWaitForWindowActive(&view));
        QQuickItem *root = view.rootObject();
        QSignalSpy picked(root, SIGNAL(picked(QColor)));
        const auto draft = [root] { return root->property("draft").value<QColor>(); };
        QCOMPARE(draft().name(), QStringLiteral("#2672d9"));

        // a drag: the draft follows, the accent comes when the button is let go
        QQuickItem *field = item(root, QStringLiteral("colorField"));
        QVERIFY(field && field->width() > 200);
        const auto at = [field](double x, double y) { return field->mapToScene(QPointF(field->width() * x, field->height() * y)).toPoint(); };
        QTest::mousePress(&view, Qt::LeftButton, {}, at(0.5, 0.5));
        const QColor first = draft();
        QVERIFY(first.name() != QStringLiteral("#2672d9"));
        QTest::mouseMove(&view, at(0.9, 0.2));
        QTRY_VERIFY(draft() != first);
        QCOMPARE(picked.count(), 0);
        QTest::mouseRelease(&view, Qt::LeftButton, {}, at(0.9, 0.2));
        QCOMPARE(picked.count(), 1);

        // the hue with the keyboard, applied once the keys stop
        QQuickItem *hue = item(root, QStringLiteral("hueBar"));
        QVERIFY(hue);
        hue->forceActiveFocus(Qt::TabFocusReason);
        const QColor before = draft();
        QTest::keyClick(&view, Qt::Key_Right);
        QTest::keyClick(&view, Qt::Key_Right);
        QVERIFY(draft() != before);
        QCOMPARE(picked.count(), 1);
        QTRY_COMPARE(picked.count(), 2);

        // a code; nonsense changes nothing
        QQuickItem *code = item(root, QStringLiteral("hexField"));
        QVERIFY(code);
        // the whole code fits, whatever the words beside it
        QVERIFY(code->property("contentWidth").toReal() <= code->width() - code->property("leftPadding").toReal() - code->property("rightPadding").toReal());
        code->forceActiveFocus(Qt::TabFocusReason);
        code->setProperty("text", QStringLiteral("#101040"));
        QTest::keyClick(&view, Qt::Key_Return);
        QCOMPARE(picked.count(), 3);
        QCOMPARE(draft().name(), QStringLiteral("#101040"));
        code->setProperty("text", QStringLiteral("zz"));
        QTest::keyClick(&view, Qt::Key_Return);
        QCOMPARE(picked.count(), 3);
        QCOMPARE(code->property("text").toString(), QStringLiteral("#101040"));

        // back to the first accent, one step at a time
        QQuickItem *undo = item(root, QStringLiteral("undoColor"));
        QVERIFY(undo);
        for (int i = 0; i < 3; ++i) {
            QVERIFY(undo->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(undo, "clicked"));
        }
        QVERIFY(!undo->isEnabled());
        QCOMPARE(draft().name(), QStringLiteral("#2672d9"));
        if (const QByteArray shots = qgetenv("RAYE_SHOTS"); !shots.isEmpty()) {
            QTest::qWait(700);
            QVERIFY(view.grabWindow().save(QString::fromLocal8Bit(shots) + QStringLiteral("/picker.png")));
        }
    }
};

QTEST_MAIN(TestAccentColors)
#include "test_accentcolors.moc"
