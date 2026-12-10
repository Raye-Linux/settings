// SPDX-License-Identifier: GPL-3.0-or-later
// The Settings window opens at the size its launch screen needs: centred,
// inside the work area, maximized on a small screen; a size saved by an
// older Settings that is too small for the page is not kept, a size the
// person chose is.
#include "categorymodel.h"
#include "modulehost.h"
#include "windowfit.h"

#include <KConfigGroup>
#include <KLocalizedContext>
#include <KSharedConfig>
#include <KWindowConfig>
#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QScreen>
#include <QStandardPaths>
#include <QTest>
#include <QWindow>

namespace {
// a 1920x1080 and a 1366x768 screen with a 48 px taskbar at the bottom
const QRect fullHd(0, 0, 1920, 1032);
const QRect laptop(0, 0, 1366, 720);
const QSize minimum(520, 480);
}

class WindowFitTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        QStandardPaths::setTestModeEnabled(true);
    }

    void init()
    {
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                      + QStringLiteral("/raye-settingsrc"));
        KSharedConfig::openConfig(QStringLiteral("raye-settingsrc"))->reparseConfiguration();
    }

    void fullHdOpensAtTheSizeThePageNeedsCentred()
    {
        const WindowFit fit = WindowSizing::fit(WindowSizing::preferred, minimum, fullHd);
        QVERIFY(!fit.maximized);
        QCOMPARE(fit.geometry.size(), WindowSizing::preferred);
        QCOMPARE(fit.geometry.center(), fullHd.center());
        QVERIFY(fullHd.contains(fit.geometry));
    }

    void laptopOpensMaximizedWithANormalSizeInsideTheWorkArea()
    {
        const WindowFit fit = WindowSizing::fit(WindowSizing::preferred, minimum, laptop);
        QVERIFY(fit.maximized);
        QVERIFY(laptop.contains(fit.geometry));
    }

    void aSmallOldSizeIsDroppedAChosenOneKept()
    {
        const WindowFit fit = WindowSizing::fit(WindowSizing::preferred, minimum, fullHd);
        const WindowFit old = WindowSizing::settle(fit, QSize(680, 720), false, false, fullHd);
        QCOMPARE(old.geometry, fit.geometry);
        const WindowFit chosen = WindowSizing::settle(fit, QSize(680, 720), false, true, fullHd);
        QCOMPARE(chosen.geometry.size(), QSize(680, 720));
        QVERIFY(!chosen.maximized);
        // a larger old size is the person's too, inside the work area
        const WindowFit large = WindowSizing::settle(fit, QSize(1500, 2000), false, false, fullHd);
        QCOMPARE(large.geometry.size(), QSize(1500, 1032));
        QVERIFY(WindowSizing::settle(fit, fit.geometry.size(), true, false, fullHd).maximized);
    }

    // the same through FrameSettings, on the screen the test runs on
    void restoreDropsAnOldSmallSize()
    {
        QWindow saved;
        saved.resize(400, 300);
        KConfigGroup group = KSharedConfig::openConfig(QStringLiteral("raye-settingsrc"))->group(QStringLiteral("Window"));
        KWindowConfig::saveWindowSize(&saved, group);
        group.sync();

        QWindow window;
        window.resize(WindowSizing::preferred);
        FrameSettings frame;
        frame.restoreWindow(&window);
        const WindowFit fit = WindowSizing::fit(WindowSizing::preferred, QSize(), window.screen()->availableGeometry());
        QCOMPARE(window.size(), fit.geometry.size());
        QCOMPARE(bool(window.windowStates() & Qt::WindowMaximized), fit.maximized);
    }

    void restoreKeepsAChosenSize()
    {
        QWindow first;
        first.resize(400, 300);
        FrameSettings frame;
        frame.saveWindow(&first);

        QWindow window;
        window.resize(WindowSizing::preferred);
        frame.restoreWindow(&window);
        QCOMPARE(window.size(), QSize(400, 300));
        QVERIFY(!(window.windowStates() & Qt::WindowMaximized));
    }

    // the guard: at the size it opens at on a 1920x1080 screen, the launch
    // screen shows every category without a scroll
    void theHomePageFitsWithoutScrolling()
    {
        QFile file(QStringLiteral(LAYOUT_FILE));
        QVERIFY(file.open(QIODevice::ReadOnly));
        CategoryModel categories;
        QVERIFY(categories.load(file.readAll(), QStringLiteral("en")));

        QQmlEngine engine;
        engine.rootContext()->setContextObject(new KLocalizedContext(&engine));
        engine.rootContext()->setContextProperty(QStringLiteral("categories"), &categories);
        QQuickView view(&engine, nullptr);
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/frame/HomeView.qml")));
        QCOMPARE(view.status(), QQuickView::Ready);
        const WindowFit fit = WindowSizing::fit(WindowSizing::preferred, minimum, fullHd);
        view.resize(fit.geometry.size());
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));

        QQuickItem *flickable = nullptr;
        for (QQuickItem *item : view.rootObject()->findChildren<QQuickItem *>()) {
            if (item->inherits("QQuickFlickable")) {
                flickable = item;
                break;
            }
        }
        QVERIFY(flickable);
        QTRY_VERIFY(flickable->property("contentHeight").toReal() > 0);
        QTest::qWait(100);
        const qreal content = flickable->property("contentHeight").toReal();
        qInfo("home: %.0f px of content in a %.0f px window", content, flickable->height());
        QVERIFY2(content <= flickable->height(),
                 qPrintable(QStringLiteral("the launch screen needs %1 px, the window gives %2")
                                .arg(content)
                                .arg(flickable->height())));
    }
};

QTEST_MAIN(WindowFitTest)
#include "test_windowfit.moc"
