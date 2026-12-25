// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons: the person's own picture for an app. The picture
// goes over the app's icon in the icon themes, in the person's own icon
// folder (~/.local/share/icons/<theme>/apps/...): the taskbar, Start and
// every app show it, nothing else reads it and the app's entry stays as it
// is. Taking the file away brings the app's own icon back.
#pragma once

#include <KConfigWatcher>
#include <QImage>
#include <QObject>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class AppIcons : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // {name, icon, own (bool), picture (url, "" without an own one)}, by name
    Q_PROPERTY(QVariantList apps READ apps NOTIFY appsChanged)
    Q_PROPERTY(int changedCount READ changedCount NOTIFY appsChanged)
    // how raye-icons draws the icons; as shipped "normal" without an outline
    Q_PROPERTY(QString colors READ colors NOTIFY styleChanged) // normal, dark, one
    Q_PROPERTY(QString outline READ outline NOTIFY styleChanged) // off, thin, thick
    Q_PROPERTY(QString outlineColor READ outlineColor NOTIFY styleChanged) // auto, accent, white, black
    Q_PROPERTY(bool styled READ styled NOTIFY styleChanged)
    // false with a pack of icons: the drawings are for Raye's own icons
    Q_PROPERTY(bool rayeIcons READ rayeIcons NOTIFY styleChanged)
    Q_PROPERTY(QString searchText READ searchText WRITE setSearchText NOTIFY appsChanged)

public:
    explicit AppIcons(QObject *parent = nullptr);

    QVariantList apps() const;
    int changedCount() const;
    QString colors() const;
    QString outline() const;
    QString outlineColor() const;
    bool styled() const;
    // all three at once: drawing the icons takes seconds. A word it does not
    // know changes nothing.
    Q_INVOKABLE void setStyle(const QString &colors, const QString &outline, const QString &outlineColor);
    bool rayeIcons() const;
    QString searchText() const { return m_search; }
    void setSearchText(const QString &text);

    // "" when it worked, "read" when the file is not a picture Raye reads
    // (PNG, JPEG, WebP), "write" when it could not be saved
    Q_INVOKABLE QString setPicture(const QString &icon, const QUrl &file);
    Q_INVOKABLE void reset(const QString &icon);
    Q_INVOKABLE void resetAll();
    Q_INVOKABLE QUrl picturesFolder() const;

    // --- the parts the tests drive ---
    static constexpr int pictureSize = 256;
    // the name of an icon theme's icon, not a path
    static bool isIconName(const QString &name);
    // a square picture of its own, decoded from the file; null when it is none
    static QImage squarePicture(const QString &path);
    // where the pictures are kept: raye/app-icons/<icon>.png
    static QString folder();
    // the themes the pictures go over: the one in use and Raye's two
    static QStringList themes();
    // puts every kept picture over the icons of a theme (a new icon pack)
    static bool dress(const QString &theme);
    // every running app reads its icons again
    static void tellApps();

Q_SIGNALS:
    void appsChanged();
    void styleChanged();

private Q_SLOTS:
    void iconsDrawn();

private:
    QTimer m_drawn;
    KConfigWatcher::Ptr m_watcher;
    void readApps();
    static bool put(const QString &icon, const QString &theme, const QByteArray &svg);
    static void take(const QString &icon);

    struct App {
        QString name;
        QString icon;
    };
    QList<App> m_apps;
    QString m_search;
};
