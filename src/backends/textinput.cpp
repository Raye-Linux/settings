// SPDX-License-Identifier: GPL-3.0-or-later
#include "textinput.h"

#include <KConfigGroup>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusVariant>
#include <QFileInfo>

TextInputSettings::TextInputSettings(QObject *parent)
    : TextInputSettings(QStringLiteral("/usr/share/applications/org.kde.plasma.keyboard.desktop"), parent)
{
}

TextInputSettings::TextInputSettings(const QString &keyboardFile, QObject *parent)
    : QObject(parent)
    , m_config(KSharedConfig::openConfig(QStringLiteral("kwinrc")))
    , m_keyboardFile(keyboardFile)
{
}

bool TextInputSettings::available() const
{
    return QFileInfo(m_keyboardFile).isFile();
}

bool TextInputSettings::onScreenKeyboard() const
{
    const KConfigGroup group = m_config->group(QStringLiteral("Wayland"));
    return available() && group.readEntry("InputMethod", QString()) == m_keyboardFile
        && group.readEntry("VirtualKeyboardEnabled", true);
}

void TextInputSettings::setOnScreenKeyboard(bool on)
{
    if (!available() || on == onScreenKeyboard())
        return;
    KConfigGroup group = m_config->group(QStringLiteral("Wayland"));
    group.writeEntry("InputMethod", on ? m_keyboardFile : QString(), KConfig::Notify);
    if (on)
        group.writeEntry("VirtualKeyboardEnabled", true);
    m_config->sync();
    // KWin only reads VirtualKeyboardEnabled when it starts
    if (on) {
        QDBusMessage enable = QDBusMessage::createMethodCall(QStringLiteral("org.kde.KWin"), QStringLiteral("/VirtualKeyboard"),
                                                             QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("Set"));
        enable << QStringLiteral("org.kde.kwin.VirtualKeyboard") << QStringLiteral("enabled") << QVariant::fromValue(QDBusVariant(true));
        QDBusConnection::sessionBus().send(enable);
    }
    // KWin looks at the setting again when told to
    QDBusConnection::sessionBus().send(QDBusMessage::createSignal(QStringLiteral("/VirtualKeyboard"),
                                                                  QStringLiteral("org.kde.kwin.VirtualKeyboard"),
                                                                  QStringLiteral("reconfigure")));
    Q_EMIT changed();
}
