// The word [Appearance] Look of rayeshellrc stands for, and the file of a
// look (raye/looks/<id>/look.json, see README.md). A look that is not one of
// Raye's first four needs its file and nothing else: "like" in it names the
// one of the four whose layout it takes.
//
// The same file as looks/lookfile.h of raye-theme: change both.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <QDebug>
#include <QFile>
#include <QHash>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

namespace RayeLook
{
inline bool builtIn(const QString &id)
{
    static const QStringList ids{QStringLiteral("windows11"), QStringLiteral("windows10"), QStringLiteral("windows7"), QStringLiteral("retro")};
    return ids.contains(id);
}

inline QString path(const QString &id)
{
    // asked at every reading of the settings; a file found once stays
    static QHash<QString, QString> found;
    if (const auto known = found.constFind(id); known != found.constEnd()) {
        return *known;
    }
    // a word, never a path
    static const QRegularExpression word(QStringLiteral("\\A[a-z][a-z0-9-]{1,31}\\z"));
    const QString file = word.match(id).hasMatch() ? QStandardPaths::locate(QStandardPaths::GenericDataLocation, QStringLiteral("raye/looks/%1/look.json").arg(id)) : QString();
    if (!file.isEmpty()) {
        found.insert(id, file);
    }
    return file;
}

// "10" and "win10" are windows10, "7" and "win7" windows7; a word without a
// file is the default look
inline QString normalize(const QString &value)
{
    const QString v = value.trimmed().toLower();
    if (v == QLatin1String("10") || v == QLatin1String("win10")) {
        return QStringLiteral("windows10");
    }
    if (v == QLatin1String("7") || v == QLatin1String("win7")) {
        return QStringLiteral("windows7");
    }
    return builtIn(v) || !path(v).isEmpty() ? v : QStringLiteral("windows11");
}

inline QJsonObject own(const QString &id)
{
    QFile file(id == QLatin1String("windows11") ? QString() : path(id));
    if (file.fileName().isEmpty() || !file.open(QIODevice::ReadOnly)) {
        return {};
    }
    QJsonParseError error;
    const QJsonObject data = QJsonDocument::fromJson(file.readAll(), &error).object();
    if (error.error != QJsonParseError::NoError) {
        qWarning() << file.fileName() << "is not a look:" << error.errorString();
    }
    return data;
}

// the look whose layout an id has: itself for the first four
inline QString base(const QString &id)
{
    if (builtIn(id)) {
        return id;
    }
    static QHash<QString, QString> bases;
    if (const auto known = bases.constFind(id); known != bases.constEnd()) {
        return *known;
    }
    const QJsonObject data = own(id);
    if (data.isEmpty()) {
        // no file, or one that is being written: ask again the next time
        return QStringLiteral("windows11");
    }
    const QString like = data.value(QLatin1String("like")).toString();
    return *bases.insert(id, builtIn(like) ? like : QStringLiteral("windows11"));
}

// the file of a look, over the file of the look it is like
inline QJsonObject read(const QString &id)
{
    const QJsonObject data = own(id);
    const QString under = base(id);
    if (under == id || data.isEmpty()) {
        return data;
    }
    QJsonObject whole = own(under);
    for (auto it = data.begin(); it != data.end(); ++it) {
        if (!it->isObject()) {
            whole.insert(it.key(), it.value());
            continue;
        }
        QJsonObject part = whole.value(it.key()).toObject();
        const QJsonObject over = it->toObject();
        for (auto v = over.begin(); v != over.end(); ++v) {
            part.insert(v.key(), v.value());
        }
        whole.insert(it.key(), part);
    }
    return whole;
}
}
