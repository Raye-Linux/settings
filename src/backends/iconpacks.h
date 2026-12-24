// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons: icon packs added from a file (.zip, .tar.gz,
// .tar.xz, .tar.bz2, .tar.zst). The file comes from anybody: only pictures
// (.svg, .png) and links between them are taken, the index of the pack is
// written anew from the few keys Raye knows, and sizes and counts are
// limited. A pack goes to ~/.local/share/icons/<its name> and never takes
// the place of icons that were not added here.
#pragma once

#include <QObject>
#include <QStringList>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class KArchiveDirectory;

class IconPacks : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // {id, name, current, picture (a folder of the pack)}: Raye's own icons (id "") first
    Q_PROPERTY(QVariantList packs READ packs NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)

public:
    explicit IconPacks(QObject *parent = nullptr);

    QVariantList packs() const;
    bool busy() const { return m_busy; }

    // added() or failed() comes when it is done
    Q_INVOKABLE void add(const QUrl &file);
    // "" for Raye's own icons
    Q_INVOKABLE void use(const QString &id);
    Q_INVOKABLE void remove(const QString &id);
    // where packs from the web are
    Q_INVOKABLE QUrl downloadsFolder() const;

    // --- the parts the tests drive ---
    struct Limits {
        qint64 archive = 400LL * 1024 * 1024;
        qint64 unpacked = 1024LL * 1024 * 1024;
        qint64 file = 4LL * 1024 * 1024;
        int files = 250000;
        int depth = 8;
    };
    // the themes of the file go to `icons`; their names, or none with `why`
    // "read" (no pack in it), "size", "taken" (such icons are there already)
    // or "write"
    static QStringList install(const QString &file, const QString &icons, QString *why, const Limits &limits);
    static bool isSafeSvg(const QByteArray &svg);
    static bool isSafeLink(const QString &target);
    static bool isPack(const QString &folder);

    // the icon theme in use
    static QString current();
    static bool isRayes(const QString &theme);
    static void write(const QString &theme);
    // the pack in use, if one is, goes with the dark or light windows of now
    static void refit();

Q_SIGNALS:
    void changed();
    void busyChanged();
    void added(const QStringList &names);
    void failed(const QString &why);

private:
    static QString iconsHome();
    bool m_busy = false;
};
