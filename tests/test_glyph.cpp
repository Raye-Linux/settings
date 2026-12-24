// SPDX-License-Identifier: GPL-3.0-or-later
// The line glyphs on a PC without a graphics card: a row that scrolled
// away takes its chevron with it, and the chevron is sharp and in the
// text colour where it is in view.
#include <QImage>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

class TestGlyph : public QObject
{
    Q_OBJECT

    static int inked(const QImage &shot, const QRect &where)
    {
        int count = 0;
        for (int y = where.top(); y <= where.bottom(); ++y)
            for (int x = where.left(); x <= where.right(); ++x)
                count += shot.pixelColor(x, y).lightness() < 128;
        return count;
    }

private Q_SLOTS:
    void initTestCase() { QQuickWindow::setGraphicsApi(QSGRendererInterface::Software); }

    void aGlyphOutOfViewIsNotDrawn()
    {
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick
            import org.raye.settings
            Window {
                width: 200; height: 300; visible: true; color: "white"
                Flickable {
                    objectName: "flick"
                    y: 100; width: 200; height: 200; clip: true
                    contentHeight: 1000
                    Glyph { x: 20; y: 10; size: 32; color: "black" }
                }
            })", QUrl());
        std::unique_ptr<QObject> root(component.create());
        QVERIFY2(root, qPrintable(component.errorString()));
        auto *window = qobject_cast<QQuickWindow *>(root.get());
        QVERIFY(window);
        QVERIFY(QTest::qWaitForWindowExposed(window));
        const QRect all(0, 0, 200, 300);

        QImage shot = window->grabWindow();
        QCOMPARE(shot.size(), all.size());
        QVERIFY(inked(shot, QRect(20, 110, 32, 32)) > 40);

        auto *flick = window->findChild<QQuickItem *>(QStringLiteral("flick"));
        QVERIFY(flick);
        // half of it, then all of it, is above the view
        flick->setProperty("contentY", 26);
        shot = window->grabWindow();
        QCOMPARE(inked(shot, QRect(0, 0, 200, 100)), 0);
        QVERIFY(inked(shot, QRect(20, 100, 32, 16)) > 10);
        flick->setProperty("contentY", 60);
        QCOMPARE(inked(window->grabWindow(), all), 0);
    }
};

QTEST_MAIN(TestGlyph)

#include "test_glyph.moc"
