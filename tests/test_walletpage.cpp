// SPDX-License-Identifier: GPL-3.0-or-later
// Accounts > Sign-in options and KDE's wallet service, with a stand-in for
// the service on a bus of its own. Like the real one, the older kwalletd6
// says "open" even when ksecretd, which keeps the wallets, does not.
#include "signin.h"

#include <KLocalizedContext>
#include <KLocalizedString>
#include <QDBusConnection>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryFile>
#include <QTest>

class FakeWallet : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.kde.KWallet")
public:
    bool open = false;
    int asked = 0;
    QStringList windows;
public Q_SLOTS:
    bool isOpen(const QString &wallet)
    {
        ++asked;
        return open && wallet == QLatin1String("kdewallet");
    }
    void changePassword(const QString &wallet, qlonglong, const QString &)
    {
        windows << wallet;
    }
};

class TestWalletPage : public QObject
{
    Q_OBJECT

    QTemporaryFile m_busConfig;
    QProcess m_daemon;
    FakeWallet m_ksecretd, m_kwalletd;
    QString m_folder;
    QStringList files() const { return QDir(m_folder).entryList(QDir::Files); }
    static QDBusConnection service() { return QDBusConnection(QStringLiteral("fake")); }

private Q_SLOTS:
    void initTestCase()
    {
        if (QStandardPaths::findExecutable(QStringLiteral("dbus-daemon")).isEmpty())
            QSKIP("dbus-daemon is missing");
        QStandardPaths::setTestModeEnabled(true);
        KLocalizedString::setApplicationDomain("raye-settings");
        m_folder = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/kwalletd");
        // a bus without service folders: one that starts programs by itself
        // would bring up the real wallet service where it is installed
        QVERIFY(m_busConfig.open());
        m_busConfig.write("<busconfig><type>session</type><listen>unix:tmpdir=/tmp</listen><policy context=\"default\">"
                          "<allow send_destination=\"*\" eavesdrop=\"true\"/><allow eavesdrop=\"true\"/><allow own=\"*\"/>"
                          "</policy></busconfig>");
        m_busConfig.close();
        m_daemon.start(QStringLiteral("dbus-daemon"),
                       {QStringLiteral("--config-file=") + m_busConfig.fileName(), QStringLiteral("--nofork"), QStringLiteral("--print-address")});
        QVERIFY(m_daemon.waitForReadyRead(5000));
        const QByteArray address = m_daemon.readLine().trimmed();
        qputenv("DBUS_SESSION_BUS_ADDRESS", address);
        QDBusConnection bus = QDBusConnection::connectToBus(QString::fromUtf8(address), QStringLiteral("fake"));
        QVERIFY(bus.isConnected());
        QVERIFY(bus.registerObject(QStringLiteral("/ksecretd"), &m_ksecretd, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerObject(QStringLiteral("/modules/kwalletd6"), &m_kwalletd, QDBusConnection::ExportAllSlots));
        QVERIFY(bus.registerService(QStringLiteral("org.kde.secretservicecompat")));
        m_kwalletd.open = true;
    }

    void init()
    {
        QVERIFY(QDir().mkpath(m_folder));
        for (const QString &name : files())
            QFile::remove(m_folder + QLatin1Char('/') + name);
        for (const char *name : {"kdewallet.kwl", "kdewallet.salt"}) {
            QFile f(m_folder + QLatin1Char('/') + QLatin1String(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
        }
        QVERIFY(service().registerService(QStringLiteral("org.kde.kwalletd6")));
        m_ksecretd.open = false;
        m_ksecretd.asked = 0;
        m_kwalletd.windows.clear();
    }

    void cleanup()
    {
        service().unregisterService(QStringLiteral("org.kde.kwalletd6"));
        for (const QString &name : files())
            QFile::remove(m_folder + QLatin1Char('/') + name);
    }

    void ksecretdSaysWhetherTheWalletIsOpen()
    {
        SignInSettings signin;
        QSignalSpy done(&signin, &SignInSettings::newWalletDone);
        m_ksecretd.open = true;
        signin.startNewWallet();
        QVERIFY(done.wait(5000));
        QCOMPARE(done.last().at(1).toString(), QStringLiteral("open"));
        QVERIFY(signin.hasWallet());

        // closed, whatever kwalletd6 says
        m_ksecretd.open = false;
        signin.startNewWallet();
        QVERIFY(done.wait(5000));
        QCOMPARE(done.last().at(1).toString(), QString());
        QVERIFY(!signin.hasWallet());
        QCOMPARE(files().size(), 2);
        QCOMPARE(m_ksecretd.asked, 2);
    }

    void thePageAsksAndSaysWhatHappens()
    {
        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/accounts/SignInPage.qml")));
        QVERIFY(view.rootObject());
        auto *page = view.rootObject();
        auto *signin = page->findChild<SignInSettings *>();
        auto *again = page->findChild<QObject *>(QStringLiteral("walletAgain"));
        QVERIFY(signin && again);
        const auto notice = [page] {
            return page->property("notice").toString();
        };
        const auto error = [page] {
            return page->property("walletError").toString();
        };

        QVERIFY(QMetaObject::invokeMethod(again, "clicked"));
        QTRY_COMPARE_WITH_TIMEOUT(m_kwalletd.windows, QStringList{QStringLiteral("kdewallet")}, 5000);
        QCOMPARE(error(), QString());

        Q_EMIT signin->passwordChanged();
        QVERIFY2(notice().contains(QLatin1String("If a window asks")), qPrintable(notice()));

        // no service, no window: the page does not promise one
        service().unregisterService(QStringLiteral("org.kde.kwalletd6"));
        signin->setWalletPassword();
        QTRY_VERIFY_WITH_TIMEOUT(!error().isEmpty(), 5000);
        QVERIFY2(!notice().contains(QLatin1String("If a window asks")), qPrintable(notice()));
        QVERIFY(notice().contains(QLatin1String("has been changed")));

        // an error that comes late leaves the notice of something else alone
        page->setProperty("notice", QStringLiteral("kept"));
        Q_EMIT signin->walletNotAsked();
        QCOMPARE(notice(), QStringLiteral("kept"));

        // who has no wallet reads only that the password changed
        for (const QString &name : files())
            QFile::remove(m_folder + QLatin1Char('/') + name);
        Q_EMIT signin->passwordChanged();
        QVERIFY2(!notice().contains(QLatin1String("window")), qPrintable(notice()));
        QCOMPARE(error(), QString());
    }

    // An error that is over takes its whole bar away, also when another
    // notice comes at the same moment.
    void theErrorBarGoesWithTheError_data()
    {
        QTest::addColumn<double>("motion");
        QTest::newRow("animations") << 1.0;
        QTest::newRow("no animations") << 0.0;
    }
    void theErrorBarGoesWithTheError()
    {
        QFETCH(double, motion);
        QQuickView view;
        view.engine()->rootContext()->setContextObject(new KLocalizedContext(view.engine()));
        view.setResizeMode(QQuickView::SizeRootObjectToView);
        auto *theme = view.engine()->singletonInstance<QObject *>("org.raye.settings", "Theme");
        QVERIFY(theme && theme->setProperty("motionFactor", motion));
        view.setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/accounts/SignInPage.qml")));
        view.resize(980, 720);
        view.show();
        QVERIFY(QTest::qWaitForWindowExposed(&view));
        auto *page = view.rootObject();
        auto *signin = page->findChild<SignInSettings *>();
        auto *bar = page->findChild<QQuickItem *>(QStringLiteral("walletError"));
        QVERIFY(signin && bar);
        QTRY_COMPARE(bar->isVisible(), false);

        Q_EMIT signin->newWalletDone(QString(), QStringLiteral("open"));
        QTRY_VERIFY(bar->isVisible() && bar->height() > 30);
        QTest::qWait(600);
        Q_EMIT signin->passwordChanged();
        QTRY_VERIFY2_WITH_TIMEOUT(!bar->isVisible(), qPrintable(QStringLiteral("height %1, wanted %2").arg(bar->height()).arg(bar->implicitHeight())), 3000);
    }

    void cleanupTestCase()
    {
        QDBusConnection::disconnectFromBus(QStringLiteral("fake"));
        m_daemon.kill();
        m_daemon.waitForFinished(5000);
    }
};

QTEST_MAIN(TestWalletPage)
#include "test_walletpage.moc"
