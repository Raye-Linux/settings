// SPDX-License-Identifier: GPL-3.0-or-later
#include "pairingagent.h"

#include <QDBusObjectPath>
#include <QRandomGenerator>

PairingAgent::PairingAgent(QObject *parent)
    : BluezQt::Agent(parent)
{
}

QDBusObjectPath PairingAgent::objectPath() const
{
    return QDBusObjectPath(QStringLiteral("/org/raye/settings/BluetoothAgent"));
}

BluezQt::Agent::Capability PairingAgent::capability() const
{
    // a screen and a yes/no answer, as the desktop's own agent: a keyboard
    // gets a code to type, a phone a code to compare
    return DisplayYesNo;
}

QString PairingAgent::fixedPin(BluezQt::Device::Type type)
{
    switch (type) {
    case BluezQt::Device::Keyboard:
    case BluezQt::Device::Phone:
    case BluezQt::Device::Computer:
        return QString();
    default:
        return QStringLiteral("0000");
    }
}

QString PairingAgent::newPin()
{
    return QStringLiteral("%1").arg(QRandomGenerator::system()->bounded(1000000), 6, 10, QLatin1Char('0'));
}

void PairingAgent::requestPinCode(BluezQt::DevicePtr device, const BluezQt::Request<QString> &request)
{
    const QString fixed = fixedPin(device->type());
    if (!fixed.isEmpty()) {
        request.accept(fixed);
        return;
    }
    const QString pin = newPin();
    Q_EMIT codeShown(device->address(), pin, QStringLiteral("type"));
    request.accept(pin);
}

void PairingAgent::displayPinCode(BluezQt::DevicePtr device, const QString &pinCode)
{
    Q_EMIT codeShown(device->address(), pinCode, QStringLiteral("type"));
}

void PairingAgent::requestPasskey(BluezQt::DevicePtr device, const BluezQt::Request<quint32> &request)
{
    // the device shows a code to type here: nothing in Settings can take
    // it yet, so the pairing is refused and says so
    Q_UNUSED(device)
    request.reject();
}

void PairingAgent::displayPasskey(BluezQt::DevicePtr device, const QString &passkey, const QString &entered)
{
    Q_UNUSED(entered)
    Q_EMIT codeShown(device->address(), passkey, QStringLiteral("type"));
}

void PairingAgent::requestConfirmation(BluezQt::DevicePtr device, const QString &passkey, const BluezQt::Request<> &request)
{
    if (m_confirmation)
        m_confirmation->reject();
    m_confirmation = request;
    Q_EMIT codeShown(device->address(), passkey, QStringLiteral("confirm"));
}

void PairingAgent::requestAuthorization(BluezQt::DevicePtr device, const BluezQt::Request<> &request)
{
    // only pairings Settings started reach this agent: the person asked
    Q_UNUSED(device)
    request.accept();
}

void PairingAgent::authorizeService(BluezQt::DevicePtr device, const QString &uuid, const BluezQt::Request<> &request)
{
    Q_UNUSED(uuid)
    if (device->isPaired())
        request.accept();
    else
        request.reject();
}

void PairingAgent::answerConfirmation(bool matches)
{
    if (!m_confirmation)
        return;
    if (matches)
        m_confirmation->accept();
    else
        m_confirmation->reject();
    m_confirmation.reset();
}

void PairingAgent::cancel()
{
    m_confirmation.reset();
    Q_EMIT codeShown(QString(), QString(), QString());
}

void PairingAgent::release()
{
    m_confirmation.reset();
}
