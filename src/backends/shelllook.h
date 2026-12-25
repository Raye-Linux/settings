// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Desktop style: rayeshellrc [Appearance] Look. The
// taskbar, Start and the window frames follow it at once (KConfig::Notify):
// "windows11" (the default), "windows10", "windows7" "retro" or a
// look of the theme that is only a file (looks/README.md there).
#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>
#include <QHash>
#include <QObject>
#include <QUrl>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

class ShellLook : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString look READ look WRITE setLook NOTIFY changed)
    Q_PROPERTY(bool windows10 READ windows10 NOTIFY changed)
    Q_PROPERTY(bool windows7 READ windows7 NOTIFY changed)
    // the person picked the accent: it wins over the one of a look
    Q_PROPERTY(bool accentChosen READ accentChosen NOTIFY changed)

public:
    explicit ShellLook(QObject *parent = nullptr);

    QString look() const;
    // anything but a known word or alias is ignored
    void setLook(const QString &look);
    bool windows10() const { return base(look()) == QLatin1String("windows10"); }
    bool windows7() const { return base(look()) == QLatin1String("windows7"); }
    bool accentChosen() const;
    // the style values of a look (raye/looks/<look>/look.json of the theme,
    // the ones every Raye app reads); nothing for the default look
    // the one of Raye's first four looks whose layout a look has
    Q_INVOKABLE static QString base(const QString &look);
    // the looks that are only a file: [{ text: name, value: id }]
    Q_INVOKABLE static QVariantList others();
    Q_INVOKABLE QVariantMap values(const QString &look, bool night);

    // the picture of a look ("wallpaper" in its file), or Raye's own by night or day
    static QUrl wallpaper(const QString &look, bool night);
    // the file of that picture for a look that is only a file, else nothing
    Q_INVOKABLE static QUrl picture(const QString &look, bool night);

    // a value of the key as the shell reads it: its aliases (10, win10, 7,
    // win7...) become the word they stand for, anything else is "windows11"
    static QString normalize(const QString &value);
    static bool isWindows10(const KSharedConfigPtr &shellrc);
    static bool isWindows7(const KSharedConfigPtr &shellrc);
    static bool isRetro(const KSharedConfigPtr &shellrc);

Q_SIGNALS:
    void changed();

private:
    KSharedConfigPtr m_config;
    KConfigWatcher::Ptr m_watcher;
    QHash<QString, QVariantMap> m_values;
};
