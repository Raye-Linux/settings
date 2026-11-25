// SPDX-License-Identifier: GPL-3.0-or-later
// A WireGuard .conf opened from Files asks the VPN page for its Add
// dialog: the request keeps one local file until the page takes it.
#include "vpnimportrequest.h"

#include <QFile>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

#include <type_traits>

class TestVpnImport : public QObject
{
    Q_OBJECT

private Q_SLOTS:
    void aPathAndAFileAddressAreTheSameFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("Work VPN.conf"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[Interface]\n");
        f.close();
        QCOMPARE(VpnImportRequest::localFile(path), path);
        QCOMPARE(VpnImportRequest::localFile(QUrl::fromLocalFile(path).toString()), path);
    }

    void whatIsNotAReadableFileIsRefused()
    {
        QTemporaryDir dir;
        QVERIFY(VpnImportRequest::localFile(QString()).isEmpty());
        QVERIFY(VpnImportRequest::localFile(dir.path()).isEmpty());
        QVERIFY(VpnImportRequest::localFile(dir.filePath(QStringLiteral("missing.conf"))).isEmpty());
        QVERIFY(VpnImportRequest::localFile(QStringLiteral("https://example.org/a.conf")).isEmpty());
    }

    void theRequestWaitsForThePageAndIsTakenOnce()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("home.conf"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        VpnImportRequest &request = *VpnImportRequest::instance();
        QSignalSpy changed(&request, &VpnImportRequest::pendingChanged);
        QVERIFY(!request.request(dir.filePath(QStringLiteral("nope.conf"))));
        QCOMPARE(changed.count(), 0);
        QVERIFY(request.request(path));
        QCOMPARE(request.pending(), path);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(request.take(), path);
        QVERIFY(request.take().isEmpty());
    }

    // The page reads `VpnImportRequest` in QML: it must be the very object
    // the window filled from --import-vpn. Qt made a second one with the
    // default constructor, so the Add dialog never opened.
    void thePageSeesTheRequestOfTheWindow()
    {
        static_assert(!std::is_default_constructible_v<VpnImportRequest>);
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("office.conf"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.close();
        QVERIFY(VpnImportRequest::instance()->request(path));
        QQmlEngine engine;
        QQmlComponent component(&engine);
        component.setData("import QtQml\nimport org.raye.settings\nQtObject { property string seen: VpnImportRequest.take() }\n", QUrl());
        QScopedPointer<QObject> object(component.create());
        QVERIFY2(object, qPrintable(component.errorString()));
        QCOMPARE(object->property("seen").toString(), path);
        QVERIFY(VpnImportRequest::instance()->pending().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVpnImport)
#include "test_vpnimport.moc"
