// SPDX-License-Identifier: GPL-3.0-or-later
#include "gamecontrollers.h"

#include <KLocalizedString>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFileSystemWatcher>
#include <QRegularExpression>
#include <QTimer>

#include <algorithm>
#include <chrono>

using namespace std::chrono_literals;

GameControllers::GameControllers(QObject *parent)
    // RAYE_CONTROLLERS_PREVIEW: another devices file, to draw the page with controllers
    : GameControllers(qEnvironmentVariable("RAYE_CONTROLLERS_PREVIEW", QStringLiteral("/proc/bus/input/devices")), parent)
{
    // /dev/input gains and loses a jsN node when a controller comes and goes
    m_watcher = new QFileSystemWatcher({QStringLiteral("/dev/input")}, this);
    connect(m_watcher, &QFileSystemWatcher::directoryChanged, this, &GameControllers::refresh);
    // nothing tells when a battery goes down
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &GameControllers::refresh);
    timer->start(30s);
}

GameControllers::GameControllers(const QString &devicesFile, QObject *parent)
    : QAbstractListModel(parent)
    , m_file(devicesFile)
{
    refresh();
}

namespace {

// "B: KEY=" as the kernel prints it: words of 64 bits, the highest first.
// The joystick and gamepad buttons, 0x120 to 0x13f, are the upper half of
// the fifth word from the end.
bool hasGameButtons(const QString &keys)
{
    constexpr int word = 0x120 / 64;
    constexpr quint64 gameButtons = 0xffffffff00000000;
    const QStringList words = keys.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    return words.size() > word && (words.at(words.size() - 1 - word).toULongLong(nullptr, 16) & gameButtons);
}

QString readLine(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readLine()).trimmed() : QString();
}

QString levelText(const QString &level)
{
    if (level == QLatin1String("Critical"))
        return i18nc("@info battery of a game controller", "Battery: almost empty");
    if (level == QLatin1String("Low"))
        return i18nc("@info battery of a game controller", "Battery: low");
    if (level == QLatin1String("Normal"))
        return i18nc("@info battery of a game controller", "Battery: OK");
    if (level == QLatin1String("High") || level == QLatin1String("Full"))
        return i18nc("@info battery of a game controller", "Battery: full");
    return {};
}

} // namespace

QString GameControllers::batteryOf(const QString &device, const QString &sys)
{
    // jsN / its input device / the controller itself, which owns the battery
    const QString base = sys + QStringLiteral("/class/input/") + QFileInfo(device).fileName() + QStringLiteral("/device/device/power_supply");
    const QStringList supplies = QDir(base).entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    if (supplies.isEmpty())
        return {};
    const QString supply = base + QLatin1Char('/') + supplies.first() + QLatin1Char('/');
    bool known = false;
    const int percent = readLine(supply + QStringLiteral("capacity")).toInt(&known);
    if (!known)
        return levelText(readLine(supply + QStringLiteral("capacity_level")));
    if (readLine(supply + QStringLiteral("status")) == QLatin1String("Charging"))
        return i18nc("@info battery of a game controller, %1 a number", "Battery: %1%, charging", percent);
    return i18nc("@info battery of a game controller, %1 a number", "Battery: %1%", percent);
}

QList<Controller> GameControllers::parse(const QByteArray &devices)
{
    static const QRegularExpression name(QStringLiteral("^N: Name=\"(.*)\"$"));
    static const QRegularExpression bus(QStringLiteral("^I: Bus=([0-9a-fA-F]{4})"));
    static const QRegularExpression handler(QStringLiteral("\\bjs([0-9]+)\\b"));
    static const QRegularExpression event(QStringLiteral("\\b(event[0-9]+)\\b"));
    static const QRegularExpression mouse(QStringLiteral("\\bmouse[0-9]+\\b"));
    QList<Controller> list;
    const QList<QByteArray> blocks = devices.split('\n');
    Controller current;
    bool isJoystick = false;
    // a pointer with absolute axes (a VM's tablet) gets a jsN as well
    bool isPointer = false;
    bool gameButtons = false;
    const auto flush = [&] {
        if (isJoystick && !current.device.isEmpty() && (!isPointer || gameButtons))
            list.append(current);
        current = {};
        isJoystick = isPointer = gameButtons = false;
    };
    for (const QByteArray &raw : blocks) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.isEmpty()) {
            flush();
            continue;
        }
        if (auto m = name.match(line); m.hasMatch()) {
            current.name = m.captured(1);
        } else if (auto m = bus.match(line); m.hasMatch()) {
            const int code = m.captured(1).toInt(nullptr, 16);
            current.bus = code == 0x03 ? QStringLiteral("usb") : code == 0x05 ? QStringLiteral("bluetooth") : QString();
        } else if (line.startsWith(QLatin1String("B: KEY="))) {
            gameButtons = hasGameButtons(line.mid(7));
        } else if (line.startsWith(QLatin1String("H: Handlers="))) {
            isPointer = mouse.match(line).hasMatch();
            if (auto m = event.match(line); m.hasMatch())
                current.event = QStringLiteral("/dev/input/") + m.captured(1);
            if (auto m = handler.match(line); m.hasMatch()) {
                isJoystick = true;
                current.device = QStringLiteral("/dev/input/js") + m.captured(1);
            }
        }
    }
    flush();
    return list;
}

void GameControllers::refresh()
{
    QFile f(m_file);
    QList<Controller> list = f.open(QIODevice::ReadOnly) ? parse(f.readAll()) : QList<Controller>{};
    for (Controller &controller : list)
        controller.battery = batteryOf(controller.device);
    const bool sameControllers = std::equal(list.cbegin(), list.cend(), m_list.cbegin(), m_list.cend(), [](const auto &a, const auto &b) {
        return a.device == b.device && a.event == b.event && a.name == b.name && a.bus == b.bus;
    });
    if (sameControllers) {
        // a reset would close the controller the person is trying
        m_list = list;
        if (!list.isEmpty())
            Q_EMIT dataChanged(index(0), index(int(list.size()) - 1), {BatteryRole});
        return;
    }
    const auto before = m_list.size();
    beginResetModel();
    m_list = list;
    endResetModel();
    if (before != m_list.size())
        Q_EMIT countChanged();
}

int GameControllers::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_list.size());
}

QVariant GameControllers::data(const QModelIndex &index, int role) const
{
    if (!checkIndex(index, CheckIndexOption::IndexIsValid))
        return {};
    const Controller &c = m_list.at(index.row());
    switch (role) {
    case Qt::DisplayRole:
    case NameRole:
        return c.name;
    case DeviceRole:
        return c.device;
    case EventRole:
        return c.event;
    case BusRole:
        return c.bus;
    case BatteryRole:
        return c.battery;
    }
    return {};
}

QHash<int, QByteArray> GameControllers::roleNames() const
{
    return {{NameRole, "name"}, {DeviceRole, "device"}, {EventRole, "event"}, {BusRole, "bus"}, {BatteryRole, "battery"}};
}
