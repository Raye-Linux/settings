// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Online games with anti-cheat: what the check says becomes what
// the page says, half an answer is no answer, and no state of the page
// promises that a game runs.
#include "anticheat.h"

#include <KLocalizedContext>
#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickView>
#include <QTemporaryDir>
#include <QTest>

namespace {

const QByteArray all =
    "secure-boot                  ok\ntpm-2.0                      ok\nmeasured-boot                ok\n"
    "lockdown-integrity           ok\nlockdown-on-boot-line        ok\nkexec-disabled               ok\n"
    "bpf-lsm                      ok\niommu-no-passthrough         ok\nsigned-kernel                ok\n"
    "eac-v2: ready\n";

QQuickItem *named(QQuickItem *item, const QString &name)
{
    if (item->objectName() == name)
        return item;
    for (QQuickItem *child : item->childItems()) {
        if (QQuickItem *found = named(child, name))
            return found;
    }
    return nullptr;
}

// the page goes first and what it put off deleting: later, the window it
// points to would be gone
struct Close {
    void operator()(QQuickView *view) const
    {
        view->setSource({});
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
        delete view;
    }
};

} // namespace

class TestAntiCheat : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    // a stand-in for raye-eac-status that answers this
    void answer(const QByteArray &text)
    {
        QFile f(m_dir.filePath(QStringLiteral("status")));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("#!/bin/sh\ncat <<'X'\n" + text + "X\nexit 1\n");
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
        f.close();
        qputenv("RAYE_EAC_STATUS", f.fileName().toUtf8());
    }

    std::unique_ptr<QQuickView, Close> page()
    {
        std::unique_ptr<QQuickView, Close> view(new QQuickView);
        view->engine()->rootContext()->setContextObject(new KLocalizedContext(view->engine()));
        view->setResizeMode(QQuickView::SizeRootObjectToView);
        view->resize(1120, 900);
        view->setSource(QUrl(QStringLiteral("qrc:/qt/qml/org/raye/settings/pages/gaming/AntiCheatPage.qml")));
        view->show();
        return view;
    }

private Q_SLOTS:
    void initTestCase()
    {
        KLocalizedString::setApplicationDomain("raye-settings");
        qputenv("RAYE_EAC_EFI", m_dir.path().toUtf8());
    }

    void theReportIsRead()
    {
        AntiCheatCheck check;
        check.setReport(all);
        QVERIFY(check.done());
        QVERIFY(check.ready());
        check.setReport(QByteArray(all).replace("tpm-2.0                      ok", "tpm-2.0                      no"));
        QVERIFY(check.done());
        QVERIFY(!check.ready());
        QCOMPARE(check.state(QStringLiteral("tpm-2.0")), QStringLiteral("no"));
        QCOMPARE(check.state(QStringLiteral("secure-boot")), QStringLiteral("ok"));
    }

    void halfAnAnswerIsNoAnswer()
    {
        AntiCheatCheck check;
        for (const QByteArray &text : {QByteArray(), QByteArray("secure-boot  ok\n"), QByteArray("eac-v2: ready\n"), QByteArray("sh: not found\n")}) {
            check.setReport(text);
            QVERIFY2(!check.done(), text.constData());
            QVERIFY2(!check.ready(), text.constData());
        }
    }

    void withoutTheToolThePageSaysSo()
    {
        qputenv("RAYE_EAC_STATUS", "/nonexistent");
        auto view = page();
        QCOMPARE(view->status(), QQuickView::Ready);
        QVERIFY(named(view->rootObject(), QStringLiteral("summary"))->property("title").toString().contains(QStringLiteral("not installed")));
        QVERIFY(!named(view->rootObject(), QStringLiteral("tpm"))->isVisible());
    }

    // whatever the answer, the page says it is no promise
    void neverAPromise_data()
    {
        QTest::addColumn<QByteArray>("report");
        QTest::newRow("everything there") << all;
        QTest::newRow("nothing there") << QByteArray(all).replace(" ok\n", " no\n");
    }
    void neverAPromise()
    {
        QFETCH(QByteArray, report);
        answer(report);
        auto view = page();
        QCOMPARE(view->status(), QQuickView::Ready);
        QQuickItem *bar = named(view->rootObject(), QStringLiteral("noPromise"));
        QTRY_VERIFY(bar->isVisible());
        QVERIFY(!bar->property("closable").toBool());
        QVERIFY(bar->property("title").toString().contains(QStringLiteral("does not mean Fortnite runs")));
    }

    // Secure Boot turned on before Raye's key is there: the PC may refuse to start
    void secureBootOffPointsToTheGuide()
    {
        answer(QByteArray(all).replace(" ok\n", " no\n"));
        auto view = page();
        QQuickItem *row = named(view->rootObject(), QStringLiteral("secure-boot"));
        QTRY_VERIFY(row->isVisible());
        QVERIFY(!row->property("ok").toBool());
        QVERIFY(row->property("description").toString().contains(QStringLiteral("Raye's key has to be added before")));
        // what Raye does itself is not something to look for in the BIOS
        QVERIFY(named(view->rootObject(), QStringLiteral("locked"))->property("description").toString().contains(QStringLiteral("by itself")));
        const QVariant wanted = view->rootObject()->property("secureBoot");
        QVERIFY(wanted.isValid() && !wanted.toBool());
    }

    void everythingThere()
    {
        answer(all);
        auto view = page();
        for (const char *name : {"secure-boot", "tpm", "iommu", "kernel", "locked"}) {
            QQuickItem *row = named(view->rootObject(), QString::fromLatin1(name));
            QVERIFY2(row, name);
            QTRY_VERIFY2(row->property("ok").toBool(), name);
        }
    }
};

QTEST_MAIN(TestAntiCheat)
#include "test_anticheat.moc"
