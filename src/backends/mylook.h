// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > My look: the whole look of this account (style, colours,
// shapes, taskbar, Start, windows, icons, background) kept under a name,
// put back with one click, shared as one file, undone or reset.
//
// A saved look is a folder in ~/.local/share/raye/my-looks: look.json and,
// when the background is a picture of the person's own, background.jpg. A
// shared look (*.rayelook) is the same data in one JSON file, the picture
// inside it as base64: no archive, so no path can point outside.
//
// A look file from somebody else is not trusted: at most 24 MB, only the
// keys and values LookStore knows, a name without control characters, and a
// picture only as PNG, JPEG or WebP, decoded with a size limit and written
// again as a new JPEG. Pinned apps, files, accounts and searches are never
// part of a look.
#pragma once

#include "lookstore.h"

#include <QElapsedTimer>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class AppearanceSettings;
class BackgroundSettings;

class MyLook : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{ id, name, mode, accent, style, picture, color }], newest first
    Q_PROPERTY(QVariantList looks READ looks NOTIFY looksChanged)
    // the parts with something to undo; "" is the whole look
    Q_PROPERTY(QStringList undoable READ undoable NOTIFY undoableChanged)
    // the parts that differ from Raye as shipped
    Q_PROPERTY(QStringList customized READ customized NOTIFY undoableChanged)
    // the picture on the desktop is a file of the person's own
    Q_PROPERTY(bool ownPicture READ ownPicture NOTIFY looksChanged)

public:
    explicit MyLook(QObject *parent = nullptr);

    QVariantList looks() const { return m_looks; }
    QStringList undoable() const;
    QStringList customized() const;
    bool ownPicture() const;

    // --- undo and reset, for every page of the look ---
    // call before a change; calls close together (a drag) are one step
    Q_INVOKABLE void remember(const QString &part);
    Q_INVOKABLE bool undo(const QString &part);
    // back to Raye as shipped; can be undone
    Q_INVOKABLE bool reset(const QString &part);
    Q_INVOKABLE bool resetAll();

    // --- the saved looks ---
    // the id of the new look, "" when it could not be written
    Q_INVOKABLE QString save(const QString &name);
    Q_INVOKABLE bool rename(const QString &id, const QString &name);
    Q_INVOKABLE bool remove(const QString &id);
    Q_INVOKABLE bool apply(const QString &id);
    Q_INVOKABLE bool exportTo(const QString &id, const QUrl &file, bool withPicture);
    // the id of the look it added; "" with error() set
    Q_INVOKABLE QString importFrom(const QUrl &file);
    // why the last import did not work: "read", "size", "format", "write"
    Q_INVOKABLE QString error() const { return m_error; }
    Q_INVOKABLE void reload();
    // a file name for a shared look, made from its name
    Q_INVOKABLE QUrl downloadsFolder() const;
    Q_INVOKABLE static QString fileNameFor(const QString &name);

    // --- the parts the tests drive ---
    static constexpr qint64 maxFileSize = 24 * 1024 * 1024;
    static QString cleanName(const QString &name);
    // what is left of a look read from anywhere once everything unknown is gone
    static QJsonObject cleaned(const QJsonObject &look);
    // the picture decoded and made small enough, null when it is not one
    static QImage decodePicture(const QByteArray &data);
    static QString folder();

    // changes closer to each other than this (ms) are one step of Undo
    static inline int oneStep = 900;

Q_SIGNALS:
    void looksChanged();
    void undoableChanged();
    void applied(const QString &name);

private:
    QJsonObject current();
    void applyLook(const QJsonObject &look, const QString &pictureFile);
    QString add(QJsonObject look, const QImage &picture);
    QString pathOf(const QString &id) const;
    QJsonObject load(const QString &id) const;
    AppearanceSettings *appearance();
    BackgroundSettings *background();

    struct Step {
        QString part;
        QJsonObject look; // for the whole look, else empty
        LookStore::Values values;
        QString picture;
    };
    QList<Step> m_steps;
    QString m_lastPart;
    QElapsedTimer m_sinceLast;
    QVariantList m_looks;
    QString m_error;
    AppearanceSettings *m_appearance = nullptr;
    BackgroundSettings *m_background = nullptr;
};
