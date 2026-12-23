// SPDX-License-Identifier: GPL-3.0-or-later
// org.raye.signin.recovery, the sign-in and lock screens' "I forgot my PIN /
// password", against a fake raye-signind.
#include "fakesignind.h"
#include "signinrecovery.h"

#include <QJsonArray>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

static QJsonObject status(bool pin, int wait = 0)
{
    return {{QStringLiteral("ok"), true}, {QStringLiteral("pin"), pin},
            {QStringLiteral("questions"), QJsonArray{QStringLiteral("pet"), QStringLiteral("city"), QStringLiteral("school")}},
            {QStringLiteral("wait"), wait}};
}

class TestSignInRecovery : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QString path() const { return dir.filePath(QStringLiteral("s")); }

    void prepare(SignInRecovery &r)
    {
        r.socketPath = path();
        r.catalogPath = QStringLiteral(SOURCE_DIR "/data/signin/questions.json");
    }

private Q_SLOTS:
    void aUserWithQuestionsCanRecover()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &) { return status(true); };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        QTRY_VERIFY(r.available());
        QVERIFY(r.hasPin());
        QCOMPARE(r.questions().size(), 3);
        qputenv("LANGUAGE", "fr");
        QVERIFY(r.questionText(QStringLiteral("pet")).startsWith(QStringLiteral("Quel")));
    }

    void noQuestionsOrNoServiceMeansNoLink()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &) {
            return QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("pin"), true}, {QStringLiteral("questions"), QJsonArray{}},
                               {QStringLiteral("hint"), QStringLiteral("the dog")}};
        };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        QTRY_COMPARE(fake.asked.size(), 1);
        QTest::qWait(50);
        QVERIFY(!r.available());
        QVERIFY(r.noQuestions());
        QCOMPARE(r.passwordHint(), QStringLiteral("the dog"));
        r.setUser(QStringLiteral("bob"));
        QVERIFY2(r.passwordHint().isEmpty(), "never the hint of the person before");

        SignInRecovery none;
        none.socketPath = dir.filePath(QStringLiteral("missing"));
        none.setUser(QStringLiteral("ana"));
        QTest::qWait(50);
        QVERIFY(!none.available());
        QVERIFY2(!none.noQuestions(), "no answer is not \"nothing saved\"");
    }

    void rightAnswersSetTheNewSecret()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &req) {
            return req.value(QLatin1String("op")).toString() == QLatin1String("recover") ? QJsonObject{{QStringLiteral("ok"), true}} : status(false);
        };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        QTRY_VERIFY(r.available());
        QSignalSpy done(&r, &SignInRecovery::recovered);
        r.recover({QStringLiteral("Rex"), QStringLiteral("Laval"), QStringLiteral("Ste-Marie")}, QStringLiteral("pin"), QStringLiteral("530217"));
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toString(), QStringLiteral("pin"));
        QVERIFY(r.hasPin());
        const QJsonObject sent = fake.asked.last();
        QCOMPARE(sent.value(QLatin1String("user")).toString(), QStringLiteral("ana"));
        QCOMPARE(sent.value(QLatin1String("kind")).toString(), QStringLiteral("pin"));
        QCOMPARE(sent.value(QLatin1String("secret")).toString(), QStringLiteral("530217"));
        QCOMPARE(sent.value(QLatin1String("answers")).toArray().size(), 3);
    }

    void closedQuestionsAndAnEncryptedDiskAreSaid()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &) {
            QJsonObject s = status(false);
            s.insert(QStringLiteral("blocked"), true);
            s.insert(QStringLiteral("encrypted"), true);
            return s;
        };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        QTRY_VERIFY(r.available());
        QVERIFY(r.property("blocked").toBool());
        QVERIFY(r.property("diskEncrypted").toBool());
        r.setUser(QStringLiteral("bob"));
        QVERIFY(!r.property("blocked").toBool());
        QVERIFY(!r.property("diskEncrypted").toBool());
    }

    void wrongAnswersCountDown()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &req) {
            return req.value(QLatin1String("op")).toString() == QLatin1String("recover")
                ? QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("wait")}, {QStringLiteral("wait"), 2}}
                : status(false);
        };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        QTRY_VERIFY(r.available());
        QSignalSpy done(&r, &SignInRecovery::recovered);
        r.recover({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, QStringLiteral("password"), QStringLiteral("x"));
        QTRY_COMPARE(r.error(), QStringLiteral("wait"));
        QCOMPARE(r.wait(), 2);
        QTRY_COMPARE_WITH_TIMEOUT(r.wait(), 0, 4000);
        QCOMPARE(r.error(), QString());
        QCOMPARE(done.count(), 0);
    }

    void anAnswerForAnotherUserIsDropped()
    {
        FakeService fake(path());
        fake.answer = [](const QJsonObject &) { return status(true); };
        SignInRecovery r;
        prepare(r);
        r.setUser(QStringLiteral("ana"));
        r.setUser(QStringLiteral("bob"));
        QTRY_COMPARE(fake.asked.size(), 2);
        QTRY_VERIFY(r.available());
        QCOMPARE(r.user(), QStringLiteral("bob"));
    }
};

QTEST_GUILESS_MAIN(TestSignInRecovery)
#include "test_signinrecovery.moc"
