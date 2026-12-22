// SPDX-License-Identifier: GPL-3.0-or-later
// Settings on a PC without a 3D driver: Qt draws the pages itself, and the
// camera picture still shows.

#include "drawnvideo.h"
#include "graphicscard.h"

#include <QDir>
#include <QFile>
#include <QMediaCaptureSession>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTest>
#include <QVideoFrame>

class GraphicsCardTest : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void initTestCase()
    {
        qunsetenv("QT_QUICK_BACKEND");
        qunsetenv("QSG_RHI_BACKEND");
        qunsetenv("LIBGL_ALWAYS_SOFTWARE");
    }

    void present_data()
    {
        QTest::addColumn<QString>("device");
        QTest::addColumn<QByteArray>("features");
        QTest::addColumn<bool>("card");
        QTest::newRow("no render node") << QString() << QByteArray() << false;
        QTest::newRow("a real card") << QStringLiteral("drm") << QByteArray() << true;
        QTest::newRow("virtual, no 3D") << QStringLiteral("virtio0") << QByteArray("01000000\n") << false;
        QTest::newRow("virtual with 3D") << QStringLiteral("virtio0") << QByteArray("11000000\n") << true;
    }

    void present()
    {
        QFETCH(QString, device);
        QFETCH(QByteArray, features);
        QFETCH(bool, card);
        QTemporaryDir sys;
        QVERIFY(QDir(sys.path()).mkpath(QStringLiteral("class/drm/card0")));
        if (!device.isEmpty()) {
            const QString path = sys.filePath(QStringLiteral("class/drm/renderD128/device/") + device);
            QVERIFY(QDir().mkpath(path));
            if (!features.isEmpty()) {
                QFile file(path + QStringLiteral("/features"));
                QVERIFY(file.open(QIODevice::WriteOnly));
                file.write(features);
            }
        }
        QCOMPARE(GraphicsCard::present(sys.path()), card);
    }

    void onlyWithoutACard()
    {
        const QString before = QQuickWindow::sceneGraphBackend();
        GraphicsCard::chooseRenderer(true);
        QCOMPARE(QQuickWindow::sceneGraphBackend(), before);
        qputenv("QT_QUICK_BACKEND", "rhi");
        GraphicsCard::chooseRenderer(false);
        QVERIFY(QQuickWindow::sceneGraphBackend() != QStringLiteral("software"));
        qunsetenv("QT_QUICK_BACKEND");
        GraphicsCard::chooseRenderer(false);
        QCOMPARE(QQuickWindow::sceneGraphBackend(), QStringLiteral("software"));
    }

    void theCameraPictureShows()
    {
        QQuickWindow window;
        window.resize(320, 240);
        window.setColor(Qt::black);
        auto *view = new DrawnVideo(window.contentItem());
        view->setSize(QSizeF(320, 240));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QMediaCaptureSession session;
        session.setVideoOutput(view);
        QCOMPARE(session.videoSink(), view->videoSink());
        QImage picture(160, 80, QImage::Format_RGB32);
        picture.fill(Qt::red);
        view->videoSink()->setVideoFrame(QVideoFrame(picture));
        QTest::qWait(300);
        const QImage shot = window.grabWindow();
        QCOMPARE(shot.pixelColor(160, 120), QColor(Qt::red));
        QCOMPARE(shot.pixelColor(160, 20), QColor(Qt::black));
    }
};

QTEST_MAIN(GraphicsCardTest)

#include "test_graphicscard.moc"
