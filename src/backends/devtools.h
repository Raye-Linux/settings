// SPDX-License-Identifier: GPL-3.0-or-later
// System > Advanced > For developers, the parts that show with
// Developer Mode: tools installed in one click (through PackageKit, which
// asks for the password with polkit; VS Code through the Store), the
// system logs, and Secure Boot read only: the firmware switch, the keys
// enrolled with mokutil, and whether the kernel loaded a driver without a
// valid signature.
#pragma once

#include <QObject>

#include <functional>
#include <QStringList>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class DevTools : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // [{ id, name, description, installed, store }]
    Q_PROPERTY(QVariantList tools READ tools NOTIFY changed)
    // the tool being installed, "" when none
    Q_PROPERTY(QString busyId READ busyId NOTIFY changed)
    // 0 to 100, -1 when not known
    Q_PROPERTY(int busyPercent READ busyPercent NOTIFY changed)
    Q_PROPERTY(bool logViewerInstalled READ logViewerInstalled NOTIFY changed)

    // 1 on, 0 off, -1 not a UEFI PC (or the firmware does not say)
    Q_PROPERTY(int secureBoot READ secureBoot NOTIFY changed)
    // the names (CN) of the keys enrolled with mokutil
    Q_PROPERTY(QStringList mokKeys READ mokKeys NOTIFY changed)
    Q_PROPERTY(bool rayeKeyEnrolled READ rayeKeyEnrolled NOTIFY changed)
    // mokutil answered: false on a PC without it, or before it did
    Q_PROPERTY(bool mokRead READ mokRead NOTIFY changed)
    // the kernel loaded a driver it could not check (taint flag E)
    Q_PROPERTY(bool unsignedModules READ unsignedModules NOTIFY changed)

    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    explicit DevTools(QObject *parent = nullptr);

    QVariantList tools() const;
    QString busyId() const { return m_busyId; }
    int busyPercent() const { return m_percent; }
    bool logViewerInstalled() const;
    int secureBoot() const { return m_secureBoot; }
    QStringList mokKeys() const { return m_mokKeys; }
    bool rayeKeyEnrolled() const;
    bool mokRead() const { return m_mokRead; }
    bool unsignedModules() const { return m_unsigned; }
    QString error() const { return m_error; }

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void install(const QString &id);
    // opens the log viewer, installs it first when it is missing
    Q_INVOKABLE void openLogs();

    // "Subject: ..., CN=Name, ..." lines of `mokutil --list-enrolled`
    static QStringList parseMokSubjects(const QString &out);
    static bool isRayeKey(const QString &name);
    // /proc/sys/kernel/tainted: bit 13 is a module without a valid signature
    static bool hasUnsignedModules(const QByteArray &tainted);

    // For the tests.
    void setRoot(const QString &root) { m_root = root; }
    void setLaunchCommand(const QStringList &command) { m_launch = command; }
    void setSecureBootPaths(const QString &efivar, const QString &tainted, const QStringList &mokutil)
    {
        m_efivar = efivar;
        m_tainted = tainted;
        m_mokutil = mokutil;
    }

Q_SIGNALS:
    void changed();

private:
    struct Tool {
        QString id;
        QString package;   // apt package, "" for a Store app
        QString storeId;   // the Store page, "" for a package
        QStringList needs; // installed when all of these exist
    };
    static const QList<Tool> &catalogue();
    bool installed(const Tool &tool) const;
    void installPackage(const QString &id, const QString &package, std::function<void()> then = {});
    void launch(const QStringList &args);

    QString m_root;
    QStringList m_launch;
    QString m_efivar;
    QString m_tainted = QStringLiteral("/proc/sys/kernel/tainted");
    QStringList m_mokutil{QStringLiteral("mokutil")};

    QString m_busyId;
    int m_percent = -1;
    int m_secureBoot = -1;
    QStringList m_mokKeys;
    bool m_mokRead = false;
    bool m_unsigned = false;
    QString m_error;
};
