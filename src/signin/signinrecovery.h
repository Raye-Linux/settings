// SPDX-License-Identifier: GPL-3.0-or-later
// org.raye.signin.recovery: "I forgot my PIN / password" on the sign-in and
// lock screens. The screens (raye-theme) load it through a Loader, so a PC
// without it simply shows no link.
//
// The answers go to raye-signind, which checks them against the person's
// hashed answers, counts the tries (growing waits) and only then writes a
// new PIN hash or runs chpasswd. Nothing here knows the answers' hash.
#pragma once

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class SignInRecovery : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString user READ user WRITE setUser NOTIFY userChanged)
    // the service answered and this person has three questions
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool hasPin READ hasPin NOTIFY changed)
    // the service answered: nothing is saved to get back in with
    Q_PROPERTY(bool noQuestions READ noQuestions NOTIFY changed)
    // what the person wrote in Setup, for after a wrong password
    Q_PROPERTY(QString passwordHint READ passwordHint NOTIFY changed)
    Q_PROPERTY(QStringList questions READ questions NOTIFY changed)
    // too many wrong answers: the questions are closed until saved again
    Q_PROPERTY(bool blocked READ blocked NOTIFY changed)
    // the disk has its own password, which this does not change
    Q_PROPERTY(bool diskEncrypted READ diskEncrypted NOTIFY changed)
    // seconds before answers may be tried again, counting down
    Q_PROPERTY(int wait READ wait NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    // "", "answers", "wait", "length", "digits", "simple", "password-rule", "unavailable"
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // for the tests
    QString socketPath;
    QString catalogPath;
    int timeout = 20000;

    explicit SignInRecovery(QObject *parent = nullptr);

    QString user() const { return m_user; }
    void setUser(const QString &user);
    bool available() const { return m_available; }
    bool hasPin() const { return m_hasPin; }
    bool noQuestions() const { return m_noQuestions; }
    QString passwordHint() const { return m_passwordHint; }
    QStringList questions() const { return m_questions; }
    bool blocked() const { return m_blocked; }
    bool diskEncrypted() const { return m_diskEncrypted; }
    int wait() const { return m_wait; }
    bool busy() const { return m_busy; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void recover(const QStringList &answers, const QString &kind, const QString &secret);
    Q_INVOKABLE QString questionText(const QString &id);

Q_SIGNALS:
    void userChanged();
    void changed();
    void recovered(const QString &kind);

private:
    void setWait(int seconds);

    QString m_user;
    bool m_available = false;
    bool m_hasPin = false;
    bool m_noQuestions = false;
    QString m_passwordHint;
    bool m_blocked = false;
    bool m_diskEncrypted = false;
    QStringList m_questions;
    int m_wait = 0;
    bool m_busy = false;
    QString m_error;
    QVariantList m_catalog;
    QTimer m_tick;
};
