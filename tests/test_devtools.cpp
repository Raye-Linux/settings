// SPDX-License-Identifier: GPL-3.0-or-later
// System > Advanced > For developers: tools in one click, the system
// logs, and Secure Boot read from the firmware, mokutil and the kernel.
#include "devtools.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

namespace {
void write(const QString &path, const QByteArray &text, bool executable = false)
{
    QVERIFY(QFileInfo(path).dir().mkpath(QStringLiteral(".")));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(text);
    file.close();
    if (executable)
        QVERIFY(file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
}

QString read(const QString &path)
{
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
}

const QByteArray mokList =
    "[key 1]\n"
    "SHA1 Fingerprint: 76:a0:92:06:58:00:bf:37:69:01:c3:72:cd:55:a9:0e:1f:de:d2:e0\n"
    "Certificate:\n"
    "    Data:\n"
    "        Issuer: C=GB, ST=Isle of Man, L=Douglas, O=Canonical Ltd., CN=Canonical Ltd. Master Certificate Authority\n"
    "        Subject: C=GB, ST=Isle of Man, L=Douglas, O=Canonical Ltd., CN=Canonical Ltd. Master Certificate Authority\n"
    "[key 2]\n"
    "SHA1 Fingerprint: 11:22\n"
    "Certificate:\n"
    "        Issuer: O=Raye Linux, CN=Raye Linux Secure Boot Signing 2026, emailAddress=contact@rayelinux.com\n"
    "        Subject: O=Raye Linux, CN=Raye Linux Secure Boot Signing 2026, emailAddress=contact@rayelinux.com\n";

QVariantMap tool(const DevTools &tools, const QString &id)
{
    for (const QVariant &v : tools.tools()) {
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    }
    return {};
}
} // namespace

class TestDevTools : public QObject
{
    Q_OBJECT

    QTemporaryDir m_tmp;

private Q_SLOTS:
    void initTestCase() { QVERIFY(m_tmp.isValid()); }

    void mokSubjects()
    {
        const QStringList keys = DevTools::parseMokSubjects(QString::fromUtf8(mokList));
        QCOMPARE(keys, (QStringList{QStringLiteral("Canonical Ltd. Master Certificate Authority"),
                                    QStringLiteral("Raye Linux Secure Boot Signing 2026")}));
        QVERIFY(DevTools::isRayeKey(keys.at(1)));
        QVERIFY(!DevTools::isRayeKey(keys.at(0)));
        QVERIFY(DevTools::parseMokSubjects(QStringLiteral("MokListRT is empty\n")).isEmpty());
    }

    void unsignedModulesBit()
    {
        QVERIFY(DevTools::hasUnsignedModules("8192\n"));
        QVERIFY(DevTools::hasUnsignedModules("12289"));
        QVERIFY(!DevTools::hasUnsignedModules("0\n"));
        QVERIFY(!DevTools::hasUnsignedModules("4097"));
        QVERIFY(!DevTools::hasUnsignedModules("nonsense"));
    }

    void toolsFollowWhatIsInstalled()
    {
        const QString root = m_tmp.path() + QStringLiteral("/root1");
        write(root + QStringLiteral("/usr/bin/git"), "", true);
        write(root + QStringLiteral("/usr/bin/make"), "", true);
        DevTools tools;
        tools.setRoot(root);
        tools.refresh();
        QVERIFY(tool(tools, QStringLiteral("git")).value(QStringLiteral("installed")).toBool());
        // build tools need the C++ compiler too, not only make
        QVERIFY(!tool(tools, QStringLiteral("build-essential")).value(QStringLiteral("installed")).toBool());
        QVERIFY(!tool(tools, QStringLiteral("cmake")).value(QStringLiteral("installed")).toBool());
        const QVariantMap code = tool(tools, QStringLiteral("vscode"));
        QVERIFY(code.value(QStringLiteral("store")).toBool());
        QVERIFY(!tools.logViewerInstalled());
        write(root + QStringLiteral("/usr/bin/g++"), "", true);
        write(root + QStringLiteral("/usr/bin/ksystemlog"), "", true);
        tools.refresh();
        QVERIFY(tool(tools, QStringLiteral("build-essential")).value(QStringLiteral("installed")).toBool());
        QVERIFY(tools.logViewerInstalled());
    }

    void storeToolOpensTheStore()
    {
        const QString log = m_tmp.path() + QStringLiteral("/launch.log");
        write(m_tmp.path() + QStringLiteral("/launch"), "#!/bin/sh\necho \"$*\" >> " + log.toUtf8() + "\n", true);
        DevTools tools;
        tools.setRoot(m_tmp.path() + QStringLiteral("/empty"));
        tools.setLaunchCommand({m_tmp.path() + QStringLiteral("/launch")});
        tools.refresh();
        tools.install(QStringLiteral("vscode"));
        QTRY_COMPARE(read(log), QStringLiteral("raye-store --open com.visualstudio.code\n"));
        QVERIFY(tools.busyId().isEmpty());
        tools.install(QStringLiteral("not-a-tool"));
        QVERIFY(tools.busyId().isEmpty());
    }

    void logsOpenTheViewer()
    {
        const QString root = m_tmp.path() + QStringLiteral("/root2");
        write(root + QStringLiteral("/usr/bin/ksystemlog"), "", true);
        const QString log = m_tmp.path() + QStringLiteral("/logs.log");
        write(m_tmp.path() + QStringLiteral("/launch2"), "#!/bin/sh\necho \"$*\" >> " + log.toUtf8() + "\n", true);
        DevTools tools;
        tools.setRoot(root);
        tools.setLaunchCommand({m_tmp.path() + QStringLiteral("/launch2")});
        tools.refresh();
        tools.openLogs();
        QTRY_COMPARE(read(log), QStringLiteral("ksystemlog\n"));
    }

    void secureBootIsRead()
    {
        const QString dir = m_tmp.path() + QStringLiteral("/sb");
        write(dir + QStringLiteral("/SecureBoot"), QByteArray("\x06\x00\x00\x00\x01", 5));
        write(dir + QStringLiteral("/tainted"), "0\n");
        write(dir + QStringLiteral("/mokutil"), "#!/bin/sh\n[ \"$1\" = --list-enrolled ] || exit 2\ncat <<'EOF'\n" + mokList + "EOF\n", true);
        DevTools tools;
        tools.setSecureBootPaths(dir + QStringLiteral("/SecureBoot"), dir + QStringLiteral("/tainted"),
                                 {dir + QStringLiteral("/mokutil")});
        tools.refresh();
        QCOMPARE(tools.secureBoot(), 1);
        QVERIFY(!tools.unsignedModules());
        QTRY_COMPARE(tools.mokKeys().size(), 2);
        QVERIFY(tools.rayeKeyEnrolled());
        QVERIFY(tools.mokRead());

        write(dir + QStringLiteral("/SecureBoot"), QByteArray("\x06\x00\x00\x00\x00", 5));
        write(dir + QStringLiteral("/tainted"), "8192\n");
        write(dir + QStringLiteral("/mokutil"), "#!/bin/sh\necho 'MokListRT is empty'\nexit 1\n", true);
        tools.refresh();
        QCOMPARE(tools.secureBoot(), 0);
        QVERIFY(tools.unsignedModules());
        QTRY_VERIFY(tools.mokKeys().isEmpty());
        QVERIFY(!tools.rayeKeyEnrolled());
    }

    void notUefi()
    {
        DevTools tools;
        tools.setSecureBootPaths(m_tmp.path() + QStringLiteral("/none/SecureBoot"), m_tmp.path() + QStringLiteral("/none/t"),
                                 {m_tmp.path() + QStringLiteral("/none/mokutil")});
        tools.refresh();
        QCOMPARE(tools.secureBoot(), -1);
        QTRY_VERIFY(!tools.mokRead());
    }
};

QTEST_MAIN(TestDevTools)
#include "test_devtools.moc"
