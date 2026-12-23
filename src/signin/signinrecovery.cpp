// SPDX-License-Identifier: GPL-3.0-or-later
#include "signinrecovery.h"
#include "signinclient.h"

#include <QJsonArray>

SignInRecovery::SignInRecovery(QObject *parent)
    : QObject(parent)
    , socketPath(SignInClient::defaultSocket)
    , catalogPath(SignInClient::defaultCatalog)
{
    m_tick.setInterval(1000);
    connect(&m_tick, &QTimer::timeout, this, [this] { setWait(m_wait - 1); });
}

void SignInRecovery::setUser(const QString &user)
{
    if (user == m_user)
        return;
    m_user = user;
    m_available = false;
    m_hasPin = false;
    m_noQuestions = false;
    m_passwordHint.clear();
    m_blocked = false;
    m_diskEncrypted = false;
    m_questions.clear();
    m_error.clear();
    setWait(0);
    Q_EMIT userChanged();
    Q_EMIT changed();
    refresh();
}

void SignInRecovery::setWait(int seconds)
{
    m_wait = qMax(0, seconds);
    if (m_wait > 0 && !m_tick.isActive())
        m_tick.start();
    if (m_wait == 0) {
        m_tick.stop();
        if (m_error == QLatin1String("wait"))
            m_error.clear();
    }
    Q_EMIT changed();
}

QString SignInRecovery::questionText(const QString &id)
{
    if (m_catalog.isEmpty())
        m_catalog = SignInClient::readCatalog(catalogPath, SignInClient::personLanguage());
    return SignInClient::textOf(m_catalog, id);
}

void SignInRecovery::refresh()
{
    if (m_user.isEmpty())
        return;
    const QString asked = m_user;
    SignInClient::request(this, socketPath, {{QStringLiteral("op"), QStringLiteral("status")}, {QStringLiteral("user"), asked}}, timeout,
                          [this, asked](const QJsonObject &a) {
        if (asked != m_user)
            return;
        m_questions.clear();
        for (const QJsonValue &id : a.value(QLatin1String("questions")).toArray())
            m_questions.append(id.toString());
        m_available = a.value(QLatin1String("ok")).toBool() && m_questions.size() == 3;
        m_hasPin = a.value(QLatin1String("ok")).toBool() && a.value(QLatin1String("pin")).toBool();
        m_noQuestions = a.value(QLatin1String("ok")).toBool() && m_questions.isEmpty();
        m_passwordHint = a.value(QLatin1String("hint")).toString();
        m_blocked = a.value(QLatin1String("ok")).toBool() && a.value(QLatin1String("blocked")).toBool();
        m_diskEncrypted = a.value(QLatin1String("ok")).toBool() && a.value(QLatin1String("encrypted")).toBool();
        setWait(a.value(QLatin1String("wait")).toInt());
    });
}

void SignInRecovery::recover(const QStringList &answers, const QString &kind, const QString &secret)
{
    if (m_busy || m_user.isEmpty())
        return;
    m_busy = true;
    m_error.clear();
    Q_EMIT changed();
    const QString asked = m_user;
    SignInClient::request(this, socketPath,
                          {{QStringLiteral("op"), QStringLiteral("recover")}, {QStringLiteral("user"), asked},
                           {QStringLiteral("answers"), QJsonArray::fromStringList(answers)},
                           {QStringLiteral("kind"), kind}, {QStringLiteral("secret"), secret}},
                          timeout, [this, asked, kind](const QJsonObject &a) {
        m_busy = false;
        if (asked != m_user) {
            Q_EMIT changed();
            return;
        }
        if (a.value(QLatin1String("ok")).toBool()) {
            m_error.clear();
            setWait(0);
            if (kind == QLatin1String("pin"))
                m_hasPin = true;
            Q_EMIT changed();
            Q_EMIT recovered(kind);
            return;
        }
        const QString said = a.value(QLatin1String("error")).toString();
        m_error = said.isEmpty() ? QStringLiteral("unavailable") : said;
        setWait(a.value(QLatin1String("wait")).toInt());
        Q_EMIT changed();
    });
}
