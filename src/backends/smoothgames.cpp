// SPDX-License-Identifier: GPL-3.0-or-later
#include "smoothgames.h"

#include <KConfig>
#include <KConfigGroup>
#include <KScreen/Config>
#include <KScreen/GetConfigOperation>
#include <KScreen/Output>
#include <KScreen/SetConfigOperation>
#include <QDBusConnection>
#include <QDBusMessage>

using KScreen::Output;

namespace
{
bool hasVrr(const KScreen::OutputPtr &o)
{
    return o->isConnected() && o->capabilities().testFlag(Output::Capability::Vrr);
}

bool applyThroughKScreen(const KScreen::ConfigPtr &config)
{
    if (!KScreen::Config::canBeApplied(config))
        return false;
    // starts by itself and deletes itself after
    new KScreen::SetConfigOperation(config);
    return true;
}
}

SmoothGames::SmoothGames(QObject *parent)
    : QObject(parent)
    , m_apply(applyThroughKScreen)
    , m_kwinrc(QStringLiteral("kwinrc"))
{
    // Hyprland has its own settings file for this
    if (!qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE")))
        return;
    auto *operation = new KScreen::GetConfigOperation();
    connect(operation, &KScreen::ConfigOperation::finished, this, [this](KScreen::ConfigOperation *op) {
        if (op->hasError())
            return;
        m_config = qobject_cast<KScreen::GetConfigOperation *>(op)->config();
        Q_EMIT changed();
    });
}

SmoothGames::SmoothGames(const KScreen::ConfigPtr &config, Apply apply, const QString &kwinrc, QObject *parent)
    : QObject(parent)
    , m_config(config)
    , m_apply(std::move(apply))
    , m_kwinrc(kwinrc)
{
}

bool SmoothGames::screenHasVrr() const
{
    if (!m_config)
        return false;
    for (const auto &o : m_config->outputs())
        if (hasVrr(o))
            return true;
    return false;
}

bool SmoothGames::enabled() const
{
    const KConfig config(m_kwinrc);
    if (!config.group(QStringLiteral("Compositing")).readEntry("AllowTearing", true))
        return false;
    if (m_config)
        for (const auto &o : m_config->outputs())
            if (hasVrr(o) && o->vrrPolicy() == Output::VrrPolicy::Never)
                return false;
    return true;
}

void SmoothGames::setEnabled(bool on)
{
    if (!m_config || on == enabled())
        return;
    KConfig config(m_kwinrc);
    KConfigGroup compositing = config.group(QStringLiteral("Compositing"));
    if (on)
        compositing.deleteEntry("AllowTearing");
    else
        compositing.writeEntry("AllowTearing", false);
    config.sync();

    bool screens = false;
    for (const auto &o : m_config->outputs()) {
        if (!hasVrr(o))
            continue;
        // "always", chosen on purpose, stays when the switch goes on
        const bool never = o->vrrPolicy() == Output::VrrPolicy::Never;
        if (on == never) {
            o->setVrrPolicy(on ? Output::VrrPolicy::Automatic : Output::VrrPolicy::Never);
            screens = true;
        }
    }
    if (screens)
        m_apply(m_config);
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")));
    Q_EMIT changed();
}
