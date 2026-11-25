// SPDX-License-Identifier: GPL-3.0-or-later
// "Open this WireGuard file": a .conf double-clicked in Files, or
// `raye-settings --import-vpn file.conf`, asks the VPN page to open its
// Add dialog with the file already chosen. One request waits here until
// the page is on screen and takes it.
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class QQmlEngine;
class QJSEngine;

class VpnImportRequest : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // the file asked for and not taken yet, as a local path; "" when none
    Q_PROPERTY(QString pending READ pending NOTIFY pendingChanged)

public:
    // the one shared by the window and the page. There is no public
    // constructor: with one, Qt builds the QML singleton itself, and the
    // page never saw the file the window was asked to add.
    static VpnImportRequest *instance();
    static VpnImportRequest *create(QQmlEngine *, QJSEngine *);

    // A path or a file:// URL -> the local path, or "" when it is no
    // readable file (a folder, a missing file, a web address).
    static QString localFile(const QString &what);

    QString pending() const { return m_pending; }
    // false when `what` is not a readable file
    bool request(const QString &what);
    // hands the file over once
    Q_INVOKABLE QString take();

Q_SIGNALS:
    void pendingChanged();

private:
    explicit VpnImportRequest(QObject *parent = nullptr);
    QString m_pending;
};
