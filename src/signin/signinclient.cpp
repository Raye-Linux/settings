// SPDX-License-Identifier: GPL-3.0-or-later
#include "signinclient.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QLocale>
#include <QPointer>
#include <QTimer>
#include <QVariantList>

#include <memory>

namespace SignInClient
{
void request(QObject *owner, const QString &socketPath, const QJsonObject &req, int timeoutMs,
             const std::function<void(const QJsonObject &)> &then)
{
    auto *socket = new QLocalSocket;
    auto *timer = new QTimer(socket);
    auto finished = std::make_shared<bool>(false);
    QPointer<QObject> alive(owner);
    auto finish = [alive, socket, then, finished](const QJsonObject &answer) {
        if (*finished)
            return;
        *finished = true;
        socket->disconnect();
        socket->abort();
        socket->deleteLater();
        if (alive)
            then(answer);
    };
    const QJsonObject unavailable{{QStringLiteral("ok"), false}, {QStringLiteral("error"), QStringLiteral("unavailable")}};
    QObject::connect(socket, &QLocalSocket::connected, socket, [socket, req] {
        socket->write(QJsonDocument(req).toJson(QJsonDocument::Compact) + '\n');
    });
    QObject::connect(socket, &QLocalSocket::readyRead, socket, [socket, finish] {
        if (socket->canReadLine())
            finish(QJsonDocument::fromJson(socket->readLine()).object());
    });
    QObject::connect(socket, &QLocalSocket::errorOccurred, socket, [finish, unavailable] { finish(unavailable); });
    QObject::connect(timer, &QTimer::timeout, socket, [finish, unavailable] { finish(unavailable); });
    timer->setSingleShot(true);
    timer->start(timeoutMs);
    socket->connectToServer(socketPath);
}

QVariantList readCatalog(const QString &path, const QString &language)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    // "hu_HU" -> "hu"; any Portuguese reads "pt_BR"
    QString key = language.left(2).toLower();
    if (key == QLatin1String("pt"))
        key = QStringLiteral("pt_BR");
    QVariantList out;
    const QJsonArray questions = QJsonDocument::fromJson(file.readAll()).object().value(QLatin1String("questions")).toArray();
    for (const QJsonValue &q : questions) {
        const QJsonObject o = q.toObject();
        out.append(QVariantMap{{QStringLiteral("id"), o.value(QLatin1String("id")).toString()},
                               {QStringLiteral("text"), o.value(o.contains(key) ? key : QStringLiteral("en")).toString()}});
    }
    return out;
}

QString textOf(const QVariantList &catalog, const QString &id)
{
    for (const QVariant &q : catalog) {
        const QVariantMap m = q.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
            return m.value(QStringLiteral("text")).toString();
    }
    return QString();
}

QString personLanguage()
{
    const QByteArray language = qgetenv("LANGUAGE");
    return language.isEmpty() ? QLocale().name() : QString::fromLatin1(language);
}
}
