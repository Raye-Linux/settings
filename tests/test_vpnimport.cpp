// SPDX-License-Identifier: GPL-3.0-or-later
// A WireGuard .conf opened from Files asks the VPN page for its Add
// dialog: the request keeps one local file until the page takes it.
#include "vpnimportrequest.h"

#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>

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
        VpnImportRequest request;
        QSignalSpy changed(&request, &VpnImportRequest::pendingChanged);
        QVERIFY(!request.request(dir.filePath(QStringLiteral("nope.conf"))));
        QCOMPARE(changed.count(), 0);
        QVERIFY(request.request(path));
        QCOMPARE(request.pending(), path);
        QCOMPARE(changed.count(), 1);
        QCOMPARE(request.take(), path);
        QVERIFY(request.take().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestVpnImport)
#include "test_vpnimport.moc"
