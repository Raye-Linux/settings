// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Shapes: how round, how see-through and how roomy Raye
// is, and how fast it moves.
//   rayeshellrc [Shapes] Corners  0 to 200, % of Raye's own corners
//   rayeshellrc [Shapes] Opacity  30 to 100, % of menus, panels and the bar
//   rayeshellrc [Shapes] Density  "compact" or "roomy"
//   kdeglobals [KDE] AnimationDurationFactor  0 (off) to 4 (slow)
// A key is there only when it was chosen; without it the look decides.
// The shell, the window borders and every Raye app follow at once.
#pragma once

#include <KConfigWatcher>
#include <KSharedConfig>
#include <QObject>
#include <QtQml/qqmlregistration.h>

class ShapesSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // what is in use, chosen or not
    Q_PROPERTY(int corners READ corners WRITE setCorners NOTIFY changed)
    Q_PROPERTY(int opacity READ opacity WRITE setOpacity NOTIFY changed)
    // "compact", "normal" or "roomy"
    Q_PROPERTY(QString density READ density WRITE setDensity NOTIFY changed)
    // 1 is normal, 0 off, 2 half as fast
    Q_PROPERTY(double animationFactor READ animationFactor WRITE setAnimationFactor NOTIFY changed)
    // the person chose it: it goes over the look
    Q_PROPERTY(bool ownCorners READ ownCorners NOTIFY changed)
    Q_PROPERTY(bool ownOpacity READ ownOpacity NOTIFY changed)

public:
    explicit ShapesSettings(QObject *parent = nullptr);

    int corners() const;
    void setCorners(int percent);
    int opacity() const;
    void setOpacity(int percent);
    QString density() const;
    void setDensity(const QString &density);
    double animationFactor() const;
    void setAnimationFactor(double factor);
    bool ownCorners() const;
    bool ownOpacity() const;

    static constexpr int usualOpacity = 85;

Q_SIGNALS:
    void changed();

private:
    // the chosen value, or -1
    int percent(const char *key, int from, int to) const;
    void write(const char *key, const QVariant &value);

    KSharedConfigPtr m_shell;
    KSharedConfigPtr m_globals;
    KConfigWatcher::Ptr m_shellWatcher;
    KConfigWatcher::Ptr m_globalsWatcher;
};
