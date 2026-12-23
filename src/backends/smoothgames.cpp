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
#include <QPointer>

using KScreen::Output;

namespace
{
bool hasVrr(const KScreen::OutputPtr &o)
{
    return o->isConnected() && o->capabilities().testFlag(Output::Capability::Vrr);
}

void readThroughKScreen(std::function<void(const KScreen::ConfigPtr &)> done)
{
    auto *operation = new KScreen::GetConfigOperation();
    // starts by itself and deletes itself after
    QObject::connect(operation, &KScreen::ConfigOperation::finished, operation, [done](KScreen::ConfigOperation *op) {
        done(op->hasError() ? KScreen::ConfigPtr() : qobject_cast<KScreen::GetConfigOperation *>(op)->config());
    });
}

void applyThroughKScreen(const KScreen::ConfigPtr &config, std::function<void(bool)> done)
{
    if (!KScreen::Config::canBeApplied(config)) {
        done(false);
        return;
    }
    auto *operation = new KScreen::SetConfigOperation(config);
    QObject::connect(operation, &KScreen::ConfigOperation::finished, operation, [done](KScreen::ConfigOperation *op) {
        done(!op->hasError());
    });
}
}

SmoothGames::SmoothGames(QObject *parent)
    : QObject(parent)
    , m_read(readThroughKScreen)
    , m_apply(applyThroughKScreen)
    , m_kwinrc(QStringLiteral("kwinrc"))
{
    // Hyprland has its own settings file for this
    if (qEnvironmentVariable("XDG_CURRENT_DESKTOP").contains(QLatin1String("KDE")))
        load();
}

SmoothGames::SmoothGames(Read read, Apply apply, const QString &kwinrc, QObject *parent)
    : QObject(parent)
    , m_read(std::move(read))
    , m_apply(std::move(apply))
    , m_kwinrc(kwinrc)
{
    load();
}

void SmoothGames::load()
{
    m_read([self = QPointer<SmoothGames>(this)](const KScreen::ConfigPtr &config) {
        if (!self || !config)
            return;
        self->m_config = config;
        self->m_enabled = self->saved();
        Q_EMIT self->changed();
    });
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

bool SmoothGames::saved() const
{
    const KConfig config(m_kwinrc);
    if (!config.group(QStringLiteral("Compositing")).readEntry("AllowTearing", true))
        return false;
    for (const auto &o : m_config->outputs())
        if (hasVrr(o) && o->vrrPolicy() == Output::VrrPolicy::Never)
            return false;
    return true;
}

void SmoothGames::setEnabled(bool on)
{
    if (!m_config || m_busy || on == m_enabled)
        return;
    m_busy = true;
    m_enabled = on;
    Q_EMIT changed();
    // the screens as they are at this click: a resolution changed or a
    // screen plugged in since the page opened must stay
    m_read([self = QPointer<SmoothGames>(this), on](const KScreen::ConfigPtr &now) {
        if (self)
            now ? self->change(now, on) : self->finish(on, false);
    });
}

void SmoothGames::change(const KScreen::ConfigPtr &now, bool on)
{
    m_config = now;
    bool screens = false;
    for (const auto &o : now->outputs()) {
        if (!hasVrr(o))
            continue;
        // "always", chosen on purpose, stays when the switch goes on
        const bool never = o->vrrPolicy() == Output::VrrPolicy::Never;
        if (on == never) {
            o->setVrrPolicy(on ? Output::VrrPolicy::Automatic : Output::VrrPolicy::Never);
            screens = true;
        }
    }
    if (!screens) {
        finish(on, true);
        return;
    }
    m_apply(now, [self = QPointer<SmoothGames>(this), on](bool ok) {
        if (self)
            self->finish(on, ok);
    });
}

void SmoothGames::finish(bool on, bool ok)
{
    m_busy = false;
    if (!ok) {
        // nothing is kept: show what was there, and read it again
        m_enabled = !on;
        Q_EMIT changed();
        load();
        return;
    }
    KConfig config(m_kwinrc);
    KConfigGroup compositing = config.group(QStringLiteral("Compositing"));
    if (on)
        compositing.deleteEntry("AllowTearing");
    else
        compositing.writeEntry("AllowTearing", false);
    config.sync();
    QDBusConnection::sessionBus().send(QDBusMessage::createMethodCall(
        QStringLiteral("org.kde.KWin"), QStringLiteral("/KWin"), QStringLiteral("org.kde.KWin"), QStringLiteral("reconfigure")));
}
