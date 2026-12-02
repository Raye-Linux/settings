// SPDX-License-Identifier: GPL-3.0-or-later
// The Bluetooth agent of Settings: what answers the system's Bluetooth
// service while the person pairs a device from Add a device.
//
// Before, the desktop's own agent (BlueDevil) answered, in a notification.
// Headphones and adapters with no screen and no keys ask only to be
// allowed, or an old fixed PIN (0000): the notification was missed, it
// timed out, and Settings said "The code did not match" (2026-11-28).
// The Bluetooth service asks the agent of the program that started the
// pairing, so this one answers for Settings' own pairings only:
//  - being allowed: yes, the person asked for it;
//  - a PIN, for a device with no keys: 0000, what such devices use;
//  - a PIN, for a keyboard, phone or computer: a new 6-digit code, shown
//    in the dialog to type on the device;
//  - a code to show or to compare: shown in the dialog, the person says
//    whether it matches.
#pragma once

#include <BluezQt/Agent>
#include <BluezQt/Device>
#include <BluezQt/Request>

#include <QString>

#include <optional>

class PairingAgent : public BluezQt::Agent
{
    Q_OBJECT

public:
    explicit PairingAgent(QObject *parent = nullptr);

    QDBusObjectPath objectPath() const override;
    Capability capability() const override;

    void requestPinCode(BluezQt::DevicePtr device, const BluezQt::Request<QString> &request) override;
    void displayPinCode(BluezQt::DevicePtr device, const QString &pinCode) override;
    void requestPasskey(BluezQt::DevicePtr device, const BluezQt::Request<quint32> &request) override;
    void displayPasskey(BluezQt::DevicePtr device, const QString &passkey, const QString &entered) override;
    void requestConfirmation(BluezQt::DevicePtr device, const QString &passkey, const BluezQt::Request<> &request) override;
    void requestAuthorization(BluezQt::DevicePtr device, const BluezQt::Request<> &request) override;
    void authorizeService(BluezQt::DevicePtr device, const QString &uuid, const BluezQt::Request<> &request) override;
    void cancel() override;
    void release() override;

    // the person's answer to "Does your device show this code?"
    void answerConfirmation(bool matches);

    // "0000" for a device with no keys to type a PIN on; empty when the
    // PIN has to be typed on the device (keyboards, phones, computers)
    static QString fixedPin(BluezQt::Device::Type type);
    // a new 6-digit PIN, with its leading zeros
    static QString newPin();

Q_SIGNALS:
    // a code to type on the device (kind "type") or to compare with the
    // one it shows (kind "confirm"); an empty code ends it
    void codeShown(const QString &address, const QString &code, const QString &kind);

private:
    std::optional<BluezQt::Request<>> m_confirmation;
};
