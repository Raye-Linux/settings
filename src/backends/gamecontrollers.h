// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Controllers: the game controllers plugged in or paired, as
// the kernel lists them (the input devices with a jsN handler), with the
// battery each one has left.
#pragma once

#include <QAbstractListModel>
#include <QList>
#include <QString>
#include <QtQml/qqmlregistration.h>

class QFileSystemWatcher;

struct Controller {
    QString name;
    QString device;    // "/dev/input/js0"
    QString event;     // "/dev/input/event17", which takes the vibration
    QString bus;       // "usb", "bluetooth" or ""
    QString battery;   // "Battery: 45%", empty when it reports none
};

class GameControllers : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles { NameRole = Qt::UserRole + 1, DeviceRole, EventRole, BusRole, BatteryRole };

    explicit GameControllers(QObject *parent = nullptr);
    // for tests: another /proc/bus/input/devices
    explicit GameControllers(const QString &devicesFile, QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void refresh();

    // the controllers in the text of /proc/bus/input/devices
    static QList<Controller> parse(const QByteArray &devices);
    // the battery of the controller behind a jsN node, in words
    static QString batteryOf(const QString &device, const QString &sys = QStringLiteral("/sys"));

Q_SIGNALS:
    void countChanged();

private:
    QString m_file;
    QList<Controller> m_list;
    QFileSystemWatcher *m_watcher = nullptr;
};
