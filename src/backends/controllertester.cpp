// SPDX-License-Identifier: GPL-3.0-or-later
#include "controllertester.h"

#include <KLocalizedString>
#include <QFile>
#include <QFileInfo>
#include <QSocketNotifier>

#include <algorithm>
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <linux/input.h>
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <utility>

namespace {

constexpr int s_microsoft = 0x045e;
constexpr int s_sony = 0x054c;
constexpr int s_nintendo = 0x057e;
constexpr qreal s_axisEnd = 32767.0;
// how far a cross must go to count as pressed
constexpr qreal s_crossPressed = 0.5;
constexpr quint16 s_vibrationMs = 700;
constexpr quint16 s_vibrationForce = 0xc000;

QString sonyName(int code)
{
    switch (code) {
    case BTN_SOUTH: return i18nc("@label button of a PlayStation controller", "Cross");
    case BTN_EAST: return i18nc("@label button of a PlayStation controller", "Circle");
    case BTN_NORTH: return i18nc("@label button of a PlayStation controller", "Triangle");
    case BTN_WEST: return i18nc("@label button of a PlayStation controller", "Square");
    case BTN_TL: return QStringLiteral("L1");
    case BTN_TR: return QStringLiteral("R1");
    case BTN_TL2: return QStringLiteral("L2");
    case BTN_TR2: return QStringLiteral("R2");
    case BTN_SELECT: return QStringLiteral("Create");
    case BTN_START: return QStringLiteral("Options");
    case BTN_MODE: return QStringLiteral("PS");
    case BTN_THUMBL: return QStringLiteral("L3");
    case BTN_THUMBR: return QStringLiteral("R3");
    }
    return {};
}

QString nintendoName(int code)
{
    switch (code) {
    case BTN_SOUTH: return QStringLiteral("B");
    case BTN_EAST: return QStringLiteral("A");
    case BTN_TL: return QStringLiteral("L");
    case BTN_TR: return QStringLiteral("R");
    case BTN_TL2: return QStringLiteral("ZL");
    case BTN_TR2: return QStringLiteral("ZR");
    case BTN_SELECT: return QStringLiteral("−");
    case BTN_START: return QStringLiteral("+");
    }
    return {};
}

// the letters of an Xbox controller, which most other makers use too
QString commonName(int code, int vendor)
{
    switch (code) {
    case BTN_SOUTH: return QStringLiteral("A");
    case BTN_EAST: return QStringLiteral("B");
    case BTN_X: return QStringLiteral("X");
    case BTN_Y: return QStringLiteral("Y");
    case BTN_TL: return QStringLiteral("LB");
    case BTN_TR: return QStringLiteral("RB");
    case BTN_TL2: return QStringLiteral("LT");
    case BTN_TR2: return QStringLiteral("RT");
    case BTN_SELECT: return QStringLiteral("View");
    case BTN_START: return QStringLiteral("Menu");
    case BTN_MODE:
        return vendor == s_microsoft ? QStringLiteral("Xbox") : i18nc("@label button of a game controller", "Home");
    case BTN_THUMBL: return i18nc("@label pressing the stick of a game controller", "Left stick");
    case BTN_THUMBR: return i18nc("@label pressing the stick of a game controller", "Right stick");
    case BTN_DPAD_LEFT: return i18nc("@label direction on the cross of a game controller", "Left");
    case BTN_DPAD_RIGHT: return i18nc("@label direction on the cross of a game controller", "Right");
    case BTN_DPAD_UP: return i18nc("@label direction on the cross of a game controller", "Up");
    case BTN_DPAD_DOWN: return i18nc("@label direction on the cross of a game controller", "Down");
    }
    return {};
}

int vendorOf(const QString &device)
{
    QFile f(QStringLiteral("/sys/class/input/") + QFileInfo(device).fileName() + QStringLiteral("/device/id/vendor"));
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed().toInt(nullptr, 16) : 0;
}

} // namespace

QString ControllerTester::buttonName(int code, int vendor)
{
    const QString own = vendor == s_sony ? sonyName(code) : vendor == s_nintendo ? nintendoName(code) : QString();
    return own.isEmpty() ? commonName(code, vendor) : own;
}

ControllerTester::ControllerTester(QObject *parent)
    : QObject(parent)
{
}

ControllerTester::~ControllerTester()
{
    close();
}

void ControllerTester::close()
{
    delete m_notifier;
    m_notifier = nullptr;
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
}

void ControllerTester::setDevice(const QString &device)
{
    if (device == m_device)
        return;
    close();
    m_device = device;
    QList<int> buttonCodes;
    QList<int> axisCodes;
    if (!device.isEmpty())
        m_fd = ::open(QFile::encodeName(device).constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd >= 0) {
        unsigned char buttons = 0;
        unsigned char axes = 0;
        std::array<__u16, KEY_MAX - BTN_MISC + 1> buttonMap{};
        std::array<__u8, ABS_CNT> axisMap{};
        ioctl(m_fd, JSIOCGBUTTONS, &buttons);
        ioctl(m_fd, JSIOCGAXES, &axes);
        ioctl(m_fd, JSIOCGBTNMAP, buttonMap.data());
        ioctl(m_fd, JSIOCGAXMAP, axisMap.data());
        for (size_t i = 0; i < buttons && i < buttonMap.size(); ++i)
            buttonCodes << buttonMap[i];
        for (size_t i = 0; i < axes && i < axisMap.size(); ++i)
            axisCodes << axisMap[i];
        m_notifier = new QSocketNotifier(m_fd, QSocketNotifier::Read, this);
        connect(m_notifier, &QSocketNotifier::activated, this, &ControllerTester::readEvents);
    }
    setLayout(buttonCodes, axisCodes, vendorOf(device));
    Q_EMIT deviceChanged();
}

void ControllerTester::setLayout(const QList<int> &buttons, const QList<int> &axes, int vendor)
{
    m_controls.clear();
    m_sticks.clear();
    m_bars.clear();
    m_axes = QList<qreal>(axes.size(), 0.0);

    for (int i = 0; i < buttons.size(); ++i) {
        const QString name = buttonName(buttons.at(i), vendor);
        m_controls.append({name.isEmpty() ? QString::number(i + 1) : name, Source::Button, i});
    }

    QList<int> left;
    for (int i = 0; i < axes.size(); ++i)
        left << i;
    // takes two axes of the list together, or none
    const auto takePair = [&](int first, int second) {
        const std::pair<int, int> pair(int(axes.indexOf(first)), int(axes.indexOf(second)));
        const bool both = left.contains(pair.first) && left.contains(pair.second);
        if (both) {
            left.removeOne(pair.first);
            left.removeOne(pair.second);
        }
        return both ? pair : std::pair(-1, -1);
    };
    const auto addStick = [&](const QString &name, std::pair<int, int> pair) {
        if (pair.first >= 0)
            m_sticks.append({name, pair.first, pair.second});
    };

    const QString rightStick = i18nc("@label", "Right stick");
    addStick(i18nc("@label", "Left stick"), takePair(ABS_X, ABS_Y));
    const bool modern = axes.contains(ABS_RX) && axes.contains(ABS_RY);
    addStick(rightStick, modern ? takePair(ABS_RX, ABS_RY) : takePair(ABS_Z, ABS_RZ));

    // the triggers, once the right stick has its axes; a wheel's pedals stay bars
    const auto triggers = modern ? takePair(ABS_Z, ABS_RZ) : m_sticks.size() == 2 ? takePair(ABS_BRAKE, ABS_GAS) : std::pair(-1, -1);
    if (triggers.first >= 0 && !buttons.contains(BTN_TL2)) {
        m_controls.append({buttonName(BTN_TL2, vendor), Source::AxisHigh, triggers.first});
        m_controls.append({buttonName(BTN_TR2, vendor), Source::AxisHigh, triggers.second});
    }
    if (const auto cross = takePair(ABS_HAT0X, ABS_HAT0Y); cross.first >= 0) {
        m_controls.append({buttonName(BTN_DPAD_LEFT, vendor), Source::AxisLow, cross.first});
        m_controls.append({buttonName(BTN_DPAD_RIGHT, vendor), Source::AxisHigh, cross.first});
        m_controls.append({buttonName(BTN_DPAD_UP, vendor), Source::AxisLow, cross.second});
        m_controls.append({buttonName(BTN_DPAD_DOWN, vendor), Source::AxisHigh, cross.second});
    }
    m_bars = left;
    Q_EMIT controlsChanged();
    Q_EMIT axesChanged();
}

void ControllerTester::readEvents()
{
    js_event event;
    ssize_t got = 0;
    while ((got = ::read(m_fd, &event, sizeof event)) == sizeof event)
        apply(event.type, event.number, event.value);
    if (got < 0 && errno == ENODEV) {
        // unplugged while the page was open
        close();
        Q_EMIT deviceChanged();
    }
}

void ControllerTester::apply(quint8 type, quint8 number, qint16 value)
{
    const bool byHand = !(type & JS_EVENT_INIT);
    type &= ~JS_EVENT_INIT;
    if (type == JS_EVENT_BUTTON) {
        press(Source::Button, number, value != 0, byHand);
    } else if (type == JS_EVENT_AXIS && number < m_axes.size()) {
        const qreal position = qBound(-1.0, value / s_axisEnd, 1.0);
        m_axes[number] = position;
        press(Source::AxisLow, number, position < -s_crossPressed, byHand);
        press(Source::AxisHigh, number, position > s_crossPressed, byHand);
        Q_EMIT axesChanged();
    }
}

void ControllerTester::press(Source source, int number, bool pressed, bool byHand)
{
    for (Control &control : m_controls) {
        if (control.source != source || control.number != number)
            continue;
        const bool tried = control.tried || (pressed && byHand);
        if (control.pressed == pressed && control.tried == tried)
            continue;
        control.pressed = pressed;
        control.tried = tried;
        Q_EMIT controlsChanged();
    }
}

void ControllerTester::restart()
{
    for (Control &control : m_controls)
        control.tried = false;
    Q_EMIT controlsChanged();
}

QVariantList ControllerTester::controls() const
{
    QVariantList list;
    for (const Control &control : m_controls)
        list.append(QVariantMap{{QStringLiteral("name"), control.name},
                                {QStringLiteral("pressed"), control.pressed},
                                {QStringLiteral("tried"), control.tried}});
    return list;
}

int ControllerTester::tried() const
{
    return int(std::count_if(m_controls.cbegin(), m_controls.cend(), [](const Control &control) { return control.tried; }));
}

QVariantList ControllerTester::sticks() const
{
    QVariantList list;
    for (const Stick &stick : m_sticks)
        list.append(QVariantMap{{QStringLiteral("name"), stick.name},
                                {QStringLiteral("x"), m_axes.at(stick.x)},
                                {QStringLiteral("y"), m_axes.at(stick.y)}});
    return list;
}

QVariantList ControllerTester::bars() const
{
    QVariantList list;
    for (const int axis : m_bars)
        list.append(m_axes.at(axis));
    return list;
}

ControllerRumble::ControllerRumble(QObject *parent)
    : QObject(parent)
{
}

ControllerRumble::~ControllerRumble()
{
    close();
}

void ControllerRumble::close()
{
    // the kernel stops and forgets the effects of a closed file
    if (m_fd >= 0)
        ::close(m_fd);
    m_fd = -1;
    m_effect = -1;
}

void ControllerRumble::setDevice(const QString &device)
{
    if (device == m_device)
        return;
    close();
    m_device = device;
    if (!device.isEmpty())
        m_fd = ::open(QFile::encodeName(device).constData(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
    if (m_fd >= 0) {
        std::array<unsigned char, FF_MAX / 8 + 1> effects{};
        const bool answered = ioctl(m_fd, EVIOCGBIT(EV_FF, effects.size()), effects.data()) >= 0;
        if (!answered || !(effects[FF_RUMBLE / 8] & (1 << (FF_RUMBLE % 8))))
            close();
    }
    Q_EMIT deviceChanged();
}

bool ControllerRumble::play(bool strong)
{
    if (m_fd < 0)
        return false;
    ff_effect effect{};
    effect.type = FF_RUMBLE;
    effect.id = m_effect;
    effect.replay.length = s_vibrationMs;
    (strong ? effect.u.rumble.strong_magnitude : effect.u.rumble.weak_magnitude) = s_vibrationForce;
    if (ioctl(m_fd, EVIOCSFF, &effect) < 0)
        return false;
    m_effect = effect.id;
    input_event start{};
    start.type = EV_FF;
    start.code = __u16(m_effect);
    start.value = 1;
    return ::write(m_fd, &start, sizeof start) == sizeof start;
}
