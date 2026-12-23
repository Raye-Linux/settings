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
    using Apply = std::function<bool(const KScreen::ConfigPtr &)>;

    explicit SmoothGames(QObject *parent = nullptr);
    // for tests: these screens, this kwinrc
    SmoothGames(const KScreen::ConfigPtr &config, Apply apply, const QString &kwinrc, QObject *parent = nullptr);

    bool available() const { return !m_config.isNull(); }
    bool enabled() const;
    bool screenHasVrr() const;
    void setEnabled(bool on);

Q_SIGNALS:
    void changed();

private:
    KScreen::ConfigPtr m_config;
    Apply m_apply;
    QString m_kwinrc;
};
