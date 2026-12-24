// SPDX-License-Identifier: GPL-3.0-or-later
#include "shapes.h"

#include "lookstore.h"
#include "shelllook.h"

#include <KConfigGroup>

#include <cmath>

namespace
{
const QString shapesGroup = QStringLiteral("Shapes");
const QString kdeGroup = QStringLiteral("KDE");
}

ShapesSettings::ShapesSettings(QObject *parent)
    : QObject(parent)
    , m_shell(KSharedConfig::openConfig(QStringLiteral("rayeshellrc")))
    , m_globals(KSharedConfig::openConfig(QStringLiteral("kdeglobals")))
    , m_shellWatcher(KConfigWatcher::create(m_shell))
    , m_globalsWatcher(KConfigWatcher::create(m_globals))
{
    connect(m_shellWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &g) {
        if (g.name() == shapesGroup || g.name() == QLatin1String("Appearance"))
            Q_EMIT changed();
    });
    connect(m_globalsWatcher.data(), &KConfigWatcher::configChanged, this, [this](const KConfigGroup &g) {
        if (g.name() == kdeGroup)
            Q_EMIT changed();
    });
}

int ShapesSettings::percent(const char *key, int from, int to) const
{
    bool ok = false;
    const int value = m_shell->group(shapesGroup).readEntry(key, QString()).toInt(&ok);
    return ok && value >= from && value <= to ? value : -1;
}

void ShapesSettings::write(const char *key, const QVariant &value)
{
    KConfigGroup g = m_shell->group(shapesGroup);
    if (value.isValid())
        g.writeEntry(key, value.toString(), KConfig::Notify);
    else
        g.deleteEntry(key, KConfig::Notify);
    m_shell->sync();
    Q_EMIT changed();
}

bool ShapesSettings::ownCorners() const
{
    return percent("Corners", 0, 200) >= 0;
}

int ShapesSettings::corners() const
{
    const int own = percent("Corners", 0, 200);
    if (own >= 0)
        return own;
    return ShellLook::isWindows10(m_shell) ? 0 : ShellLook::isWindows7(m_shell) || ShellLook::isRetro(m_shell) ? 75 : 100;
}

void ShapesSettings::setCorners(int value)
{
    value = qBound(0, value, 200);
    if (value != corners() || !ownCorners())
        write("Corners", value);
}

bool ShapesSettings::ownOpacity() const
{
    return percent("Opacity", 30, 100) >= 0;
}

int ShapesSettings::opacity() const
{
    const int own = percent("Opacity", 30, 100);
    return own >= 0 ? own : usualOpacity;
}

void ShapesSettings::setOpacity(int value)
{
    value = qBound(30, value, 100);
    if (value != opacity() || !ownOpacity())
        write("Opacity", value);
}

QString ShapesSettings::density() const
{
    const QString own = m_shell->group(shapesGroup).readEntry("Density", QString());
    return own == QLatin1String("compact") || own == QLatin1String("roomy") ? own : QStringLiteral("normal");
}

void ShapesSettings::setDensity(const QString &value)
{
    if (value == density())
        return;
    if (value == QLatin1String("compact") || value == QLatin1String("roomy"))
        write("Density", value);
    else if (value == QLatin1String("normal"))
        write("Density", {});
}

double ShapesSettings::animationFactor() const
{
    const double factor = m_globals->group(kdeGroup).readEntry("AnimationDurationFactor", 1.0);
    return std::isfinite(factor) ? qBound(0.0, factor, 4.0) : 1.0;
}

void ShapesSettings::setAnimationFactor(double factor)
{
    if (!std::isfinite(factor))
        return;
    factor = qBound(0.0, factor, 4.0);
    if (qFuzzyCompare(factor + 1, animationFactor() + 1))
        return;
    m_globals->group(kdeGroup).writeEntry("AnimationDurationFactor", factor, KConfig::Notify);
    m_globals->sync();
    LookStore::tellCompositor();
    Q_EMIT changed();
}
