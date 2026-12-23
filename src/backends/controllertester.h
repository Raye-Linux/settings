// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Controllers: tries one controller. ControllerTester follows its
// buttons and sticks and remembers which buttons were pressed;
// ControllerRumble makes it vibrate.
#pragma once

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqmlregistration.h>

class QSocketNotifier;

class ControllerTester : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY deviceChanged)
    // false when the device could not be read
    Q_PROPERTY(bool working READ working NOTIFY deviceChanged)
    // everything a finger presses, triggers and cross included: name, pressed, tried
    Q_PROPERTY(QVariantList controls READ controls NOTIFY controlsChanged)
    Q_PROPERTY(int tried READ tried NOTIFY controlsChanged)
    // name, x and y from -1 to 1
    Q_PROPERTY(QVariantList sticks READ sticks NOTIFY axesChanged)
    // the axes that are neither: a wheel, pedals. -1 to 1
    Q_PROPERTY(QVariantList bars READ bars NOTIFY axesChanged)

public:
    explicit ControllerTester(QObject *parent = nullptr);
    ~ControllerTester() override;

    QString device() const { return m_device; }
    void setDevice(const QString &device);
    bool working() const { return m_fd >= 0; }
    QVariantList controls() const;
    int tried() const;
    QVariantList sticks() const;
    QVariantList bars() const;

    // forgets which buttons were pressed
    Q_INVOKABLE void restart();

    // what the controller has: kernel codes in the joystick device's order
    void setLayout(const QList<int> &buttons, const QList<int> &axes, int vendor);
    // applies one js_event (type, number, value) to the state
    void apply(quint8 type, quint8 number, qint16 value);

    // the name printed on a button, empty when it only has a number
    static QString buttonName(int code, int vendor);

Q_SIGNALS:
    void deviceChanged();
    void controlsChanged();
    void axesChanged();

private:
    enum class Source { Button, AxisLow, AxisHigh };
    struct Control {
        QString name;
        Source source;
        int number;
        bool pressed = false;
        bool tried = false;
    };
    struct Stick {
        QString name;
        int x;
        int y;
    };

    void close();
    void readEvents();
    void press(Source source, int number, bool pressed, bool byHand);

    QString m_device;
    int m_fd = -1;
    QSocketNotifier *m_notifier = nullptr;
    QList<Control> m_controls;
    QList<Stick> m_sticks;
    QList<int> m_bars;
    QList<qreal> m_axes;
};

class ControllerRumble : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    // "/dev/input/event17"
    Q_PROPERTY(QString device READ device WRITE setDevice NOTIFY deviceChanged)
    Q_PROPERTY(bool available READ available NOTIFY deviceChanged)

public:
    explicit ControllerRumble(QObject *parent = nullptr);
    ~ControllerRumble() override;

    QString device() const { return m_device; }
    void setDevice(const QString &device);
    bool available() const { return m_fd >= 0; }

    // a short vibration of the strong motor or of the light one
    Q_INVOKABLE bool play(bool strong);

Q_SIGNALS:
    void deviceChanged();

private:
    void close();

    QString m_device;
    int m_fd = -1;
    qint16 m_effect = -1;
};
