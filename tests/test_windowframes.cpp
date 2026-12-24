// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Title bars and borders: what is written in kwinrc and
// rayerc, that buttons a person added stay, and the page as Settings shows it.
#include "mylook.h"
#include "windowframes.h"

#include <KConfig>
#include <KConfigGroup>
#include <KLocalizedContext>
#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>

#include <functional>

namespace {

QStringList qmlWarnings;

void collect(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    if (type != QtDebugMsg && type != QtInfoMsg
        && (qstrcmp(context.category, "qml") == 0 || qstrncmp(context.category, "qt.qml", 6) == 0
            || message.contains(QLatin1String("qrc:")))) {
        qmlWarnings << message;
    }
    fprintf(stderr, "%s\n", qPrintable(message));
}

QString stored(const char *file, const QString &group, const char *key)
{
    return KConfig(QString::fromLatin1(file)).group(group).readEntry(key, QStringLiteral("<absent>"));
}

const QStringList usual{QStringLiteral("minimize"), QStringLiteral("maximize"), QStringLiteral("close")};

}

class TestWindowFrames : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    const QString kwin = QStringLiteral("org.kde.kdecoration2");
    const QString raye = QStringLiteral("Windeco");

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("raye-settings");
        QVERIFY(m_dir.isValid());
        const QString system = m_dir.filePath(QStringLiteral("xdg"));
        QDir().mkpath(m_dir.filePath(QStringLiteral("config")));
        QDir().mkpath(system);
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_CONFIG_DIRS", system.toUtf8());
        qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/nonexistent");
        // the shell of the same release
        KConfig shell(system + QStringLiteral("/rayeshellrc"), KConfig::SimpleConfig);
        shell.group(QStringLiteral("Taskbar")).writeEntry("Order", "start,apps,tray,quick,clock");
        shell.sync();
    }

    // the retro look has square buttons in a 30 pixel bar, until a style is chosen
    void retroSizes()
    {
        KConfigGroup shell(KSharedConfig::openConfig(QStringLiteral("rayeshellrc")), QStringLiteral("Appearance"));
        shell.writeEntry("Look", "retro");
        shell.sync();
        WindowFrames frames;
        QCOMPARE(frames.drawnStyle(), QStringLiteral("retro"));
        QCOMPARE(frames.buttonStyle(), QStringLiteral("auto"));
        QCOMPARE(frames.buttonWidth(), 21);
        QCOMPARE(frames.titleBarHeight(), 30);
        QCOMPARE(frames.size(), QStringLiteral("medium"));
        QVERIFY(!frames.wideClose());
        shell.deleteEntry("Look");
        shell.sync();
        QCOMPARE(WindowFrames().drawnStyle(), QStringLiteral("wide"));
    }

    void letters()
    {
        QCOMPARE(WindowFrames::orderIn(QString(), QStringLiteral("IAX")), usual);
        QCOMPARE(WindowFrames::orderIn(QStringLiteral("XIA"), QString()), QStringList({usual.at(2), usual.at(0), usual.at(1)}));
        // a button taken away in KDE's own settings still has its place
        QCOMPARE(WindowFrames::orderIn(QString(), QStringLiteral("AX")), QStringList({usual.at(1), usual.at(0), usual.at(2)}));
        using Pair = std::pair<QString, QString>;
        QCOMPARE(WindowFrames::lettersFor(QStringLiteral("MS"), QStringLiteral("HIAX"), QStringLiteral("right"), usual),
                 Pair(QStringLiteral("MS"), QStringLiteral("HIAX")));
        QCOMPARE(WindowFrames::lettersFor(QStringLiteral("MS"), QStringLiteral("HIAX"), QStringLiteral("left"), usual),
                 Pair(QStringLiteral("IAXMS"), QStringLiteral("H")));
    }

    void buttonsAreWritten()
    {
        WindowFrames frames;
        QVERIFY(frames.rayeFrames());
        QCOMPARE(frames.side(), QStringLiteral("right"));
        QCOMPARE(frames.order(), usual);

        // Close keeps the corner when the row goes to the other side
        frames.setSide(QStringLiteral("left"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("XAI"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QString());
        frames.setOrder({QStringLiteral("close"), QStringLiteral("minimize"), QStringLiteral("maximize")});
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("XIA"));
        // neither half a row nor an unknown side is written
        frames.setOrder({QStringLiteral("close")});
        frames.setSide(QStringLiteral("top"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("XIA"));
        frames.setSide(QStringLiteral("right"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("AIX"));
        frames.setOrder(usual);
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("IAX"));
    }

    void frameIsWritten()
    {
        WindowFrames frames;
        QCOMPARE(frames.buttonStyle(), QStringLiteral("auto"));
        QCOMPARE(frames.borderWidth(), 1);
        QCOMPARE(frames.borderColorMode(), QStringLiteral("auto"));

        frames.setButtonStyle(QStringLiteral("dots"));
        QCOMPARE(stored("rayerc", raye, "ButtonStyle"), QStringLiteral("dots"));
        frames.setBorderWidth(40);
        QCOMPARE(stored("rayerc", raye, "OutlineWidth"), QStringLiteral("6"));

        frames.setBorderColorMode(QStringLiteral("accent"));
        QCOMPARE(stored("rayerc", raye, "AccentBorder"), QStringLiteral("true"));
        frames.setBorderColor(QColor(0x12, 0xab, 0x34));
        QCOMPARE(stored("rayerc", raye, "OutlineColor"), QStringLiteral("#12ab34"));
        QCOMPARE(frames.borderColorMode(), QStringLiteral("custom"));
        frames.setBorderColorMode(QStringLiteral("auto"));
        QCOMPARE(stored("rayerc", raye, "OutlineColor"), QStringLiteral("<absent>"));
        QCOMPARE(stored("rayerc", raye, "AccentBorder"), QStringLiteral("false"));
        QCOMPARE(frames.borderColorMode(), QStringLiteral("auto"));
        frames.setButtonStyle(QStringLiteral("auto"));
        frames.setBorderWidth(1);
    }

    void buttonsAreHidden()
    {
        WindowFrames frames;
        frames.showButton(QStringLiteral("minimize"), false);
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("AX"));
        QCOMPARE(frames.shownButtons(), QStringList({usual.at(1), usual.at(2)}));
        // away from the other side too, and Close cannot be hidden
        frames.setSide(QStringLiteral("left"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("XA"));
        frames.showButton(QStringLiteral("close"), false);
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("XA"));
        frames.showButton(QStringLiteral("minimize"), true);
        QCOMPARE(frames.shownButtons().size(), 3);
        frames.setSide(QStringLiteral("right"));
        frames.setOrder(usual);
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("IAX"));
    }

    void sizesAndClose()
    {
        WindowFrames frames;
        QCOMPARE(frames.size(), QStringLiteral("medium"));
        QCOMPARE(frames.buttonWidth(), 46);
        QCOMPARE(frames.titleBarHeight(), 32);
        QVERIFY(!frames.wideClose());
        QVERIFY(frames.ownCloseColor());

        frames.setSize(QStringLiteral("large"));
        QCOMPARE(stored("rayerc", raye, "ButtonWidth"), QStringLiteral("58"));
        QCOMPARE(stored("rayerc", raye, "TitleBarHeight"), QStringLiteral("40"));
        // the ready size follows into another style
        frames.setButtonStyle(QStringLiteral("dots"));
        QCOMPARE(frames.size(), QStringLiteral("large"));
        QCOMPARE(frames.buttonWidth(), 32);
        frames.setButtonWidth(500);
        QCOMPARE(stored("rayerc", raye, "ButtonWidth"), QStringLiteral("80"));
        QCOMPARE(frames.size(), QStringLiteral("custom"));
        // sizes made for the dots do not
        frames.setButtonStyle(QStringLiteral("glass"));
        QCOMPARE(frames.size(), QStringLiteral("medium"));
        QCOMPARE(stored("rayerc", raye, "ButtonWidth"), QStringLiteral("<absent>"));
        QVERIFY(frames.wideClose());
        frames.setWideClose(false);
        QCOMPARE(stored("rayerc", raye, "WideClose"), QStringLiteral("no"));
        frames.setSignSize(14);
        frames.setCloseColor(QColor(0x20, 0x60, 0xff));
        QCOMPARE(stored("rayerc", raye, "CloseColor"), QStringLiteral("#2060ff"));
        QVERIFY(!frames.ownCloseColor());
        frames.setSide(QStringLiteral("left"));

        MyLook look;
        QVERIFY(look.customized().contains(QStringLiteral("windows")));
        QVERIFY(look.reset(QStringLiteral("windows")));
        for (const char *key : {"ButtonStyle", "ButtonWidth", "ButtonHeight", "SignSize", "TitleBarHeight", "WideClose", "CloseColor"})
            QCOMPARE(stored("rayerc", raye, key), QStringLiteral("<absent>"));
        QCOMPARE(stored("kwinrc", kwin, "ButtonsOnLeft"), QStringLiteral("<absent>"));
        QCOMPARE(frames.side(), QStringLiteral("right"));
        QCOMPARE(frames.order(), usual);
    }

    // every row is found by search, and the page says nothing in the log
    void page()
    {
        QFile fragment(QStringLiteral(SOURCE_DIR "/data/search/windowframes.json"));
        QVERIFY(fragment.open(QIODevice::ReadOnly));
        QStringList indexed;
        const QJsonArray entries = QJsonDocument::fromJson(fragment.readAll()).object().value(QStringLiteral("entries")).toArray();
        for (const QJsonValue &v : entries) {
            const QString id = v.toObject().value(QStringLiteral("id")).toString();
            QVERIFY2(id.startsWith(QLatin1String("personalization/window-frames#")), qPrintable(id));
            indexed << id.section(QLatin1Char('#'), 1);
        }
        QVERIFY(!indexed.isEmpty());

        qmlWarnings.clear();
        const auto previous = qInstallMessageHandler(collect);
        {
            QQuickView view;
            view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
            view.setResizeMode(QQuickView::SizeRootObjectToView);
            view.resize(1120, 760);
            view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/personalization/WindowFramesPage.qml")));
            QCOMPARE(view.status(), QQuickView::Ready);
            view.show();
            QVERIFY(QTest::qWaitForWindowExposed(&view));
            QTest::qWait(200);

            QVariant ids;
            QVERIFY(QMetaObject::invokeMethod(view.rootObject(), "searchIds", Q_RETURN_ARG(QVariant, ids)));
            QStringList drawn = ids.toStringList();
            drawn.removeDuplicates(); // an Expander and its header carry the same id
            drawn.sort();
            indexed.sort();
            QCOMPARE(drawn.join(QLatin1Char(' ')), indexed.join(QLatin1Char(' ')));

            // Close dragged to the first place, with the mouse
            std::function<QQuickItem *(QQuickItem *, const QString &)> find = [&find](QQuickItem *item, const QString &name) -> QQuickItem * {
                if (item->objectName() == name)
                    return item;
                for (QQuickItem *child : item->childItems()) {
                    if (QQuickItem *found = find(child, name))
                        return found;
                }
                return nullptr;
            };
            QQuickItem *close = find(view.rootObject(), QStringLiteral("orderItem-close"));
            QVERIFY(close);
            const QPoint from = close->mapToScene(QPointF(close->width() / 2, close->height() / 2)).toPoint();
            const QPoint to = from - QPoint(int(close->width() * 2.2), 0);
            QTest::mousePress(&view, Qt::LeftButton, {}, from);
            for (int i = 1; i <= 10; ++i)
                QTest::mouseMove(&view, from + (to - from) * i / 10, 10);
            QTest::mouseRelease(&view, Qt::LeftButton, {}, to);
            QTRY_COMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("XIA"));
            // and one place to the right again with the keyboard
            QTest::keyClick(&view, Qt::Key_Right, Qt::ControlModifier);
            QTRY_COMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("IXA"));

            // the shared row at the end takes both moves back
            QQuickItem *undo = find(view.rootObject(), QStringLiteral("undo"));
            QVERIFY(undo);
            QTRY_VERIFY(undo->isEnabled());
            for (int i = 0; i < 2 && undo->isEnabled(); ++i)
                QVERIFY(QMetaObject::invokeMethod(undo, "clicked"));
            QTRY_COMPARE(stored("kwinrc", kwin, "ButtonsOnRight"), QStringLiteral("<absent>"));
        }
        qInstallMessageHandler(previous);
        QVERIFY2(qmlWarnings.isEmpty(), qPrintable(qmlWarnings.join(QLatin1Char('\n'))));
    }
};

QTEST_MAIN(TestWindowFrames)
#include "test_windowframes.moc"
