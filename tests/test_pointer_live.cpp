// A pointer change has to reach the running desktop at once, on a private
// session bus with a stand-in for plasma-apply-cursortheme that, like the
// real one, does nothing when the theme is already the current one.
#include <QDBusConnection>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include "backends/accessibility.h"

class Listener : public QObject
{
    Q_OBJECT
public Q_SLOTS:
    void notifyChange(int type, int arg)
    {
        Q_EMIT told(type, arg);
    }
Q_SIGNALS:
    void told(int type, int arg);
};

// A window manager without graphics acceleration, as in safe graphics.
class PlainKWin : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.kwin.Effects")
public Q_SLOTS:
    bool isEffectSupported(const QString &effect)
    {
        return effect != QLatin1String("shakecursor");
    }
};

class TestPointerLive : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;
    QProcess m_bus;

    static bool writeScript(const QString &path, const QByteArray &body)
    {
        QFile f(path);
        if (!f.open(QIODevice::WriteOnly))
            return false;
        f.write("#!/bin/sh\n" + body + '\n');
        f.close();
        return f.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }

private Q_SLOTS:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(QStringLiteral("config")).toUtf8());
        qputenv("XDG_CONFIG_DIRS", m_dir.filePath(QStringLiteral("xdg")).toUtf8());
        qputenv("HOME", m_dir.filePath(QStringLiteral("home")).toUtf8());

        const QString tool = m_dir.filePath(QStringLiteral("plasma-apply-cursortheme"));
        QVERIFY(writeScript(tool, "exit 0"));
        // stands in for xrdb and keeps what it is given
        QVERIFY(writeScript(m_dir.filePath(QStringLiteral("xrdb")), "cat >'" + m_dir.filePath(QStringLiteral("resources")).toUtf8() + "'"));
        qputenv("PATH", QByteArray(m_dir.path().toUtf8() + ':' + qgetenv("PATH")));

        m_bus.start(QStringLiteral("dbus-daemon"), {QStringLiteral("--session"), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        QVERIFY(m_bus.waitForReadyRead(10000));
        qputenv("DBUS_SESSION_BUS_ADDRESS", m_bus.readLine().trimmed());
        QVERIFY(QDBusConnection::sessionBus().isConnected());
    }

    void sizeChangeIsAnnounced()
    {
        Listener listener;
        QVERIFY(QDBusConnection::sessionBus().connect(QString(), QStringLiteral("/KGlobalSettings"), QStringLiteral("org.kde.KGlobalSettings"),
                                                      QStringLiteral("notifyChange"), &listener, SLOT(notifyChange(int, int))));
        QSignalSpy spy(&listener, &Listener::told);
        PointerSettings pointer;
        pointer.setSize(48);
        QCOMPARE(pointer.size(), 48);
        QVERIFY(spy.wait(5000));
        // 5 is "the pointer changed": the window manager loads it again
        QCOMPARE(spy.first().at(0).toInt(), 5);
    }

    void sizeChangeReachesX11()
    {
        PointerSettings pointer;
        pointer.setSize(64);
        QFile f(m_dir.filePath(QStringLiteral("resources")));
        QVERIFY(f.open(QIODevice::ReadOnly));
        QVERIFY(f.readAll().contains("Xcursor.size: 64\n"));
    }

    void shakeNeedsAWindowManagerThatCan()
    {
        // nothing to ask: the switch stays usable
        QVERIFY(PointerSettings().shakeSupported());
        PlainKWin kwin;
        QDBusConnection bus = QDBusConnection::sessionBus();
        QVERIFY(bus.registerObject(QStringLiteral("/Effects"), &kwin, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QStringLiteral("org.kde.KWin")));
        QVERIFY(!PointerSettings().shakeSupported());
        bus.unregisterService(QStringLiteral("org.kde.KWin"));
    }

    void cleanupTestCase()
    {
        m_bus.kill();
        m_bus.waitForFinished();
    }
};

QTEST_GUILESS_MAIN(TestPointerLive)
#include "test_pointer_live.moc"
