// SPDX-License-Identifier: GPL-3.0-or-later
// Sign-in options' PIN and security questions, against a fake raye-signind
// on a private socket: what the page sends, and what it makes of the answers.
#include "signinmethods.h"
#include "fakesignind.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

class TestSignInMethods : public QObject
{
    Q_OBJECT
    QTemporaryDir dir;
    QString catalog() const { return QStringLiteral(SOURCE_DIR "/data/signin/questions.json"); }
    QString socketPath() const { return dir.filePath(QStringLiteral("s")); }

private Q_SLOTS:
    void statusFillsTheCards()
    {
        FakeService fake(socketPath());
        fake.answer = [](const QJsonObject &) {
            return QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("pin"), true},
                               {QStringLiteral("questions"), QJsonArray{QStringLiteral("pet"), QStringLiteral("city"), QStringLiteral("car")}},
                               {QStringLiteral("wait"), 0}};
        };
        SignInMethods m(socketPath(), QStringLiteral("ana"), catalog(), QStringLiteral("en"));
        QTRY_VERIFY(m.available());
        QVERIFY(m.hasPin());
        QCOMPARE(m.questions(), QStringList({QStringLiteral("pet"), QStringLiteral("city"), QStringLiteral("car")}));
        QCOMPARE(fake.asked.first().value(QLatin1String("op")).toString(), QStringLiteral("status"));
        QCOMPARE(fake.asked.first().value(QLatin1String("user")).toString(), QStringLiteral("ana"));
    }

    void noServiceHidesEverything()
    {
        SignInMethods m(dir.filePath(QStringLiteral("none")), QStringLiteral("ana"), catalog(), QStringLiteral("en"));
        QTRY_VERIFY(!m.busy());
        QVERIFY(!m.available());
        QVERIFY(!m.hasPin());
    }

    void aSilentServiceTimesOut()
    {
        FakeService fake(socketPath());
        fake.silent = true;
        SignInMethods m(socketPath(), QStringLiteral("ana"), catalog(), QStringLiteral("en"));
        m.timeout = 200;
        m.refresh();
        QTRY_VERIFY_WITH_TIMEOUT(!m.busy(), 3000);
        QVERIFY(!m.available());
    }

    void setPinSendsPasswordAndPinAndSaysWhy()
    {
        FakeService fake(socketPath());
        fake.answer = [](const QJsonObject &req) {
            if (req.value(QLatin1String("op")).toString() == QLatin1String("set-pin"))
                return QJsonObject{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("password")}};
            return QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("pin"), false}};
        };
        SignInMethods m(socketPath(), QStringLiteral("ana"), catalog(), QStringLiteral("en"));
        QTRY_VERIFY(m.available());
        QSignalSpy done(&m, &SignInMethods::done);
        m.setPin(QStringLiteral("wrong"), QStringLiteral("482916"));
        QTRY_COMPARE(m.error(), QStringLiteral("password"));
        QCOMPARE(done.count(), 0);
        const QJsonObject sent = fake.asked.last();
        QCOMPARE(sent.value(QLatin1String("pin")).toString(), QStringLiteral("482916"));
        QCOMPARE(sent.value(QLatin1String("password")).toString(), QStringLiteral("wrong"));
    }

    void aChangeThatWorksRefreshes()
    {
        FakeService fake(socketPath());
        bool set = false;
        fake.answer = [&set](const QJsonObject &req) {
            if (req.value(QLatin1String("op")).toString() == QLatin1String("set-questions")) {
                set = true;
                return QJsonObject{{QStringLiteral("ok"), true}};
            }
            return QJsonObject{{QStringLiteral("ok"), true}, {QStringLiteral("pin"), false},
                               {QStringLiteral("questions"), set ? QJsonArray{QStringLiteral("pet"), QStringLiteral("food"), QStringLiteral("car")} : QJsonArray{}}};
        };
        SignInMethods m(socketPath(), QStringLiteral("ana"), catalog(), QStringLiteral("en"));
        QTRY_VERIFY(m.available());
        QSignalSpy done(&m, &SignInMethods::done);
        m.setQuestions(QStringLiteral("pw"), {QStringLiteral("pet"), QStringLiteral("food"), QStringLiteral("car")},
                       {QStringLiteral("Rex"), QStringLiteral("Pizza"), QStringLiteral("Lada")});
        QTRY_COMPARE(done.count(), 1);
        QCOMPARE(done.first().first().toString(), QStringLiteral("set-questions"));
        QTRY_COMPARE(m.questions().size(), 3);
        QCOMPARE(m.error(), QString());
    }

    void pinRulesMatchTheService_data()
    {
        QTest::addColumn<QString>("pin");
        QTest::addColumn<QString>("confirm");
        QTest::addColumn<QString>("problem");
        QTest::newRow("good") << "482916" << "482916" << "";
        QTest::newRow("short") << "482" << "482" << "length";
        QTest::newRow("long") << "4829164829164" << "4829164829164" << "length";
        QTest::newRow("letters") << "48a9" << "48a9" << "digits";
        QTest::newRow("same") << "1111" << "1111" << "simple";
        QTest::newRow("up") << "123456" << "123456" << "simple";
        QTest::newRow("down") << "9876" << "9876" << "simple";
        QTest::newRow("mismatch") << "482916" << "482917" << "mismatch";
    }
    void pinRulesMatchTheService()
    {
        QFETCH(QString, pin);
        QFETCH(QString, confirm);
        QFETCH(QString, problem);
        QCOMPARE(SignInMethods::pinProblem(pin, confirm), problem);
    }

    void questionsReadInTheUsersLanguage()
    {
        const auto first = [this](const QString &language) {
            return SignInMethods::readCatalog(catalog(), language).value(0).toMap().value(QStringLiteral("text")).toString();
        };
        QCOMPARE(SignInMethods::readCatalog(catalog(), QStringLiteral("fr_CA")).size(), 8);
        QVERIFY(first(QStringLiteral("fr_CA")).startsWith(QStringLiteral("Quel")));
        QVERIFY(first(QStringLiteral("de")).startsWith(QStringLiteral("Wie")));
        QVERIFY(first(QStringLiteral("pt_PT")).startsWith(QStringLiteral("Qual")));
        QVERIFY(first(QStringLiteral("ja")).startsWith(QStringLiteral("What")));
    }
};

QTEST_GUILESS_MAIN(TestSignInMethods)
#include "test_signinmethods.moc"
