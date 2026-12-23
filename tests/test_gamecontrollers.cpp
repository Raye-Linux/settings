// SPDX-License-Identifier: GPL-3.0-or-later
#include "controllertester.h"
#include "gamecontrollers.h"

#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <linux/input.h>
#include <linux/joystick.h>

namespace {

// two controllers and a keyboard, the way the kernel writes them
const QByteArray devices = R"(I: Bus=0011 Vendor=0001 Product=0001 Version=ab41
N: Name="AT Translated Set 2 keyboard"
H: Handlers=sysrq kbd event3 leds

I: Bus=0003 Vendor=045e Product=028e Version=0114
N: Name="Microsoft X-Box 360 pad"
H: Handlers=event17 js0

I: Bus=0005 Vendor=054c Product=0ce6 Version=8100
N: Name="DualSense Wireless Controller"
H: Handlers=event21 js1

I: Bus=0005 Vendor=054c Product=0ce6 Version=8100
N: Name="DualSense Wireless Controller Motion Sensors"
H: Handlers=event22
)";

} // namespace

class TestGameControllers : public QObject
{
    Q_OBJECT
private Q_SLOTS:
    void readsTheKernelList()
    {
        const QList<Controller> list = GameControllers::parse(devices);
        QCOMPARE(list.size(), 2);
        QCOMPARE(list.at(0).name, QStringLiteral("Microsoft X-Box 360 pad"));
        QCOMPARE(list.at(0).device, QStringLiteral("/dev/input/js0"));
        QCOMPARE(list.at(0).bus, QStringLiteral("usb"));
        QCOMPARE(list.at(1).bus, QStringLiteral("bluetooth"));
        QCOMPARE(list.at(1).device, QStringLiteral("/dev/input/js1"));
    }

    // A pointer with absolute axes gets a jsN node from the kernel as well
    // (a VM's tablet, some receivers): a mouse, not a controller. One that
    // also has a gamepad's buttons is a controller all the same, and a
    // device with axes only (pedals) stays.
    void pointersAreNotControllers()
    {
        const QList<Controller> list = GameControllers::parse(R"(I: Bus=0003 Vendor=0627 Product=0001 Version=0001
N: Name="QEMU QEMU USB Tablet"
H: Handlers=mouse1 event3 js0
B: EV=1f
B: KEY=70000 0 0 0 0

I: Bus=0000 Vendor=0000 Product=0000 Version=0000
N: Name="spice vdagent tablet"
H: Handlers=mouse2 event5 js1
B: KEY=1f0000 0 0 0 0

I: Bus=0003 Vendor=28de Product=1142 Version=0111
N: Name="Pad with a trackpad"
H: Handlers=mouse3 event6 js2
B: KEY=7fdb000000030000 0 0 0 0

I: Bus=0003 Vendor=046d Product=c294 Version=0111
N: Name="Pedals"
H: Handlers=event7 js3
B: ABS=7
)");
        QStringList names;
        for (const Controller &c : list)
            names << c.name;
        QCOMPARE(names, QStringList({QStringLiteral("Pad with a trackpad"), QStringLiteral("Pedals")}));
    }

    void modelFollowsTheFile()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("devices"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(devices);
        f.close();
        GameControllers model(path);
        QCOMPARE(model.rowCount(), 2);
        QCOMPARE(model.data(model.index(1), GameControllers::NameRole).toString(), QStringLiteral("DualSense Wireless Controller"));

        QSignalSpy count(&model, &GameControllers::countChanged);
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write(devices.left(devices.indexOf("I: Bus=0005")));
        f.close();
        model.refresh();
        QCOMPARE(model.rowCount(), 1);
        QCOMPARE(count.count(), 1);
    }

    void noFileNoControllers()
    {
        GameControllers model(QStringLiteral("/nonexistent/devices"));
        QCOMPARE(model.rowCount(), 0);
    }

    void knowsWhereTheVibrationGoes()
    {
        const QList<Controller> list = GameControllers::parse(devices);
        QCOMPARE(list.at(0).event, QStringLiteral("/dev/input/event17"));
        QCOMPARE(list.at(1).event, QStringLiteral("/dev/input/event21"));
    }

    // the way the kernel lays it out: the joystick, its input device, and
    // the controller itself, which owns the battery
    void readsTheBattery()
    {
        QTemporaryDir sys;
        const QString battery = sys.filePath(QStringLiteral("class/input/js1/device/device/power_supply/ps-controller-battery-1/"));
        QVERIFY(QDir().mkpath(battery));
        const auto put = [&](const char *name, const QByteArray &text) {
            QFile f(battery + QLatin1String(name));
            QVERIFY(f.open(QIODevice::WriteOnly));
            f.write(text);
        };
        put("capacity", "45\n");
        put("status", "Discharging\n");
        QCOMPARE(GameControllers::batteryOf(QStringLiteral("/dev/input/js1"), sys.path()), QStringLiteral("Battery: 45%"));
        put("status", "Charging\n");
        QCOMPARE(GameControllers::batteryOf(QStringLiteral("/dev/input/js1"), sys.path()), QStringLiteral("Battery: 45%, charging"));
        // some only say a word
        QVERIFY(QFile::remove(battery + QStringLiteral("capacity")));
        put("status", "Discharging\n");
        put("capacity_level", "Low\n");
        QCOMPARE(GameControllers::batteryOf(QStringLiteral("/dev/input/js1"), sys.path()), QStringLiteral("Battery: low"));
        put("capacity_level", "Unknown\n");
        QCOMPARE(GameControllers::batteryOf(QStringLiteral("/dev/input/js1"), sys.path()), QString());
        QCOMPARE(GameControllers::batteryOf(QStringLiteral("/dev/input/js0"), sys.path()), QString());
    }

    // a battery that changes must not close the controller the person opened
    void sameControllersKeepTheirRows()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("devices"));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(devices);
        f.close();
        GameControllers model(path);
        QSignalSpy reset(&model, &QAbstractItemModel::modelReset);
        QSignalSpy changed(&model, &QAbstractItemModel::dataChanged);
        model.refresh();
        QCOMPARE(reset.count(), 0);
        QCOMPARE(changed.count(), 1);
    }

    void buttonsCarryTheNamePrintedOnThem()
    {
        constexpr int microsoft = 0x045e;
        constexpr int sony = 0x054c;
        constexpr int nintendo = 0x057e;
        QCOMPARE(ControllerTester::buttonName(BTN_SOUTH, microsoft), QStringLiteral("A"));
        QCOMPARE(ControllerTester::buttonName(BTN_X, microsoft), QStringLiteral("X"));
        QCOMPARE(ControllerTester::buttonName(BTN_TL, microsoft), QStringLiteral("LB"));
        QCOMPARE(ControllerTester::buttonName(BTN_SOUTH, sony), QStringLiteral("Cross"));
        QCOMPARE(ControllerTester::buttonName(BTN_WEST, sony), QStringLiteral("Square"));
        QCOMPARE(ControllerTester::buttonName(BTN_TL2, sony), QStringLiteral("L2"));
        QCOMPARE(ControllerTester::buttonName(BTN_SOUTH, nintendo), QStringLiteral("B"));
        QCOMPARE(ControllerTester::buttonName(BTN_EAST, nintendo), QStringLiteral("A"));
        QCOMPARE(ControllerTester::buttonName(BTN_TL2, nintendo), QStringLiteral("ZL"));
        // a joystick only has numbers
        QCOMPARE(ControllerTester::buttonName(BTN_TRIGGER, microsoft), QString());
    }

    // an Xbox controller: its triggers and its cross are axes for the
    // kernel, and buttons for the person
    void everyButtonIsTried()
    {
        ControllerTester tester;
        tester.setLayout({BTN_SOUTH, BTN_EAST}, {ABS_X, ABS_Y, ABS_Z, ABS_RX, ABS_RY, ABS_RZ, ABS_HAT0X, ABS_HAT0Y}, 0x045e);
        const auto names = [&] {
            QStringList list;
            for (const QVariant &c : tester.controls())
                list << c.toMap().value(QStringLiteral("name")).toString();
            return list;
        };
        QCOMPARE(names(), QStringList({QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("LT"), QStringLiteral("RT"),
                                       QStringLiteral("Left"), QStringLiteral("Right"), QStringLiteral("Up"), QStringLiteral("Down")}));
        QCOMPARE(tester.tried(), 0);

        // what the kernel sends on opening is not the person pressing
        tester.apply(JS_EVENT_BUTTON | JS_EVENT_INIT, 0, 1);
        QCOMPARE(tester.tried(), 0);
        QVERIFY(tester.controls().at(0).toMap().value(QStringLiteral("pressed")).toBool());

        tester.apply(JS_EVENT_BUTTON, 0, 1);
        tester.apply(JS_EVENT_BUTTON, 0, 0);
        QCOMPARE(tester.tried(), 1);
        const QVariantMap a = tester.controls().at(0).toMap();
        QVERIFY(!a.value(QStringLiteral("pressed")).toBool());
        QVERIFY(a.value(QStringLiteral("tried")).toBool());

        // a trigger rests at the bottom of its axis; a touch is not a press
        tester.apply(JS_EVENT_AXIS, 2, -30000);
        QCOMPARE(tester.tried(), 1);
        tester.apply(JS_EVENT_AXIS, 2, 32767);
        QCOMPARE(tester.tried(), 2);

        tester.apply(JS_EVENT_BUTTON, 1, 1);
        tester.apply(JS_EVENT_AXIS, 5, 32767);
        for (const qint16 end : {qint16(-32767), qint16(32767)}) {
            tester.apply(JS_EVENT_AXIS, 6, end);
            tester.apply(JS_EVENT_AXIS, 7, end);
        }
        QCOMPARE(tester.tried(), 8);
        QCOMPARE(tester.controls().size(), 8);
        // the last push of the cross was to the right and down
        QVERIFY(!tester.controls().at(4).toMap().value(QStringLiteral("pressed")).toBool());
        QVERIFY(tester.controls().at(5).toMap().value(QStringLiteral("pressed")).toBool());
    }

    void sticksFollowTheHand()
    {
        ControllerTester tester;
        tester.setLayout({BTN_SOUTH}, {ABS_X, ABS_Y, ABS_RX, ABS_RY}, 0x045e);
        QCOMPARE(tester.sticks().size(), 2);
        QSignalSpy buttons(&tester, &ControllerTester::controlsChanged);
        tester.apply(JS_EVENT_AXIS, 1, -32767);
        tester.apply(JS_EVENT_AXIS, 2, 16384);
        QCOMPARE(tester.sticks().at(0).toMap().value(QStringLiteral("y")).toReal(), -1.0);
        QVERIFY(qAbs(tester.sticks().at(1).toMap().value(QStringLiteral("x")).toReal() - 0.5) < 0.01);
        QCOMPARE(buttons.count(), 0);
    }

    // an older pad: the right stick is on Z and RZ, there are no triggers
    void anOlderPadHasNoTriggersOnItsStick()
    {
        ControllerTester tester;
        tester.setLayout({BTN_TRIGGER, BTN_THUMB}, {ABS_X, ABS_Y, ABS_Z, ABS_RZ}, 0x0079);
        QCOMPARE(tester.sticks().size(), 2);
        QCOMPARE(tester.controls().size(), 2);
        QCOMPARE(tester.controls().at(1).toMap().value(QStringLiteral("name")).toString(), QStringLiteral("2"));
    }

    // pedals, a wheel: what is no stick is a bar
    void otherAxesAreBars()
    {
        ControllerTester tester;
        tester.setLayout({}, {ABS_WHEEL, ABS_GAS}, 0x046d);
        QCOMPARE(tester.sticks().size(), 0);
        QCOMPARE(tester.bars().size(), 2);
        tester.apply(JS_EVENT_AXIS, 1, 32767);
        QCOMPARE(tester.bars().at(1).toReal(), 1.0);
        // an axis or a button the layout did not announce changes nothing
        tester.apply(JS_EVENT_AXIS, 9, 32767);
        tester.apply(JS_EVENT_BUTTON, 9, 1);
        QCOMPARE(tester.tried(), 0);
    }

    void noVibrationSaysSo()
    {
        ControllerRumble rumble;
        rumble.setDevice(QStringLiteral("/nonexistent/event0"));
        QVERIFY(!rumble.available());
        QVERIFY(!rumble.play(true));
        // a device that takes no effects
        rumble.setDevice(QStringLiteral("/dev/null"));
        QVERIFY(!rumble.available());
    }

    void unreadableDeviceSaysSo()
    {
        ControllerTester tester;
        tester.setDevice(QStringLiteral("/nonexistent/js0"));
        QVERIFY(!tester.working());
        QVERIFY(tester.controls().isEmpty());
    }
};

QTEST_GUILESS_MAIN(TestGameControllers)
#include "test_gamecontrollers.moc"
