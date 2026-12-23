// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Smoother full-screen games: one switch over what KWin already
// does for a full-screen game. Variable refresh rate (each screen that has
// it, set to "when a full-screen window asks") and tearing (only for a game
// that asks, only where the graphics driver can). On is KWin's own default.
#pragma once

#include <KScreen/Types>
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include <functional>

class SmoothGames : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // the screens are read and Plasma's window manager is the one running
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool screenHasVrr READ screenHasVrr NOTIFY changed)

public:
    // the screens as they are now, or null
    using Read = std::function<void(std::function<void(const KScreen::ConfigPtr &)>)>;
    // puts them in place and says whether that worked
    using Apply = std::function<void(const KScreen::ConfigPtr &, std::function<void(bool)>)>;

    explicit SmoothGames(QObject *parent = nullptr);
    // for tests: these screens, this kwinrc
    SmoothGames(Read read, Apply apply, const QString &kwinrc, QObject *parent = nullptr);

    bool available() const { return !m_config.isNull(); }
    bool enabled() const { return m_enabled; }
    bool screenHasVrr() const;
    void setEnabled(bool on);

Q_SIGNALS:
    void changed();

private:
    void load();
    bool saved() const;
    void change(const KScreen::ConfigPtr &now, bool on);
    void finish(bool on, bool ok);

    KScreen::ConfigPtr m_config;
    Read m_read;
    Apply m_apply;
    QString m_kwinrc;
    // what the switch shows
    bool m_enabled = true;
    bool m_busy = false;
};
