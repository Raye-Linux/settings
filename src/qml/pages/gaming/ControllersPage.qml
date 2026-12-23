// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Controllers: the game controllers on this PC and the battery
// they have left. Each one can be opened to try its buttons, its sticks and
// its vibration.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Gaming"), target: "gaming" },
             { text: i18nc("@title settings page", "Controllers") }]

    GameControllers { id: controllers }

    EmptyState {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s6
        visible: controllers.count === 0
        iconName: "org.raye.settings-controllers"
        title: i18nc("@info", "No controller connected")
        message: i18nc("@info", "Plug a controller in with a cable, or pair a wireless one in Bluetooth & devices.")
        Button {
            text: i18nc("@action:button", "Bluetooth & devices")
            onClicked: Router.navigate("devices")
        }
    }

    SectionHeader {
        text: i18nc("@title:group", "Connected controllers")
        first: true
        visible: controllers.count > 0
    }

    Repeater {
        model: controllers
        delegate: Expander {
            id: row
            required property string name
            required property string device
            required property string event
            required property string bus
            required property string battery
            readonly property string connection: row.bus === "bluetooth" ? i18nc("@info", "Connected with Bluetooth")
                                                 : row.bus === "usb" ? i18nc("@info", "Connected with a cable")
                                                 : i18nc("@info", "Connected")

            Layout.fillWidth: true
            iconName: "org.raye.settings-controllers"
            iconFallback: "input-gamepad"
            title: row.name
            description: row.battery === "" ? row.connection : row.connection + " · " + row.battery

            ControllerTester {
                id: tester
                device: row.expanded ? row.device : ""
            }

            ControllerRumble {
                id: rumble
                device: row.expanded ? row.event : ""
            }

            ExpanderRow {
                readonly property int total: tester.controls.length
                title: i18nc("@label", "Buttons")
                description: !tester.working ? i18nc("@info", "This controller can't be read right now.")
                           : tester.tried === 0 ? i18nc("@info", "Press each button: it lights up here.")
                           : tester.tried < total ? i18nc("@info %1 and %2 are numbers", "%1 of %2 buttons work so far. Press the others.", tester.tried, total)
                           : i18nc("@info", "Every button works.")
                Flow {
                    objectName: "buttons"
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    width: 340
                    spacing: 6
                    Repeater {
                        // the number, so that a press does not build every button again
                        model: tester.controls.length
                        delegate: Rectangle {
                            required property int index
                            readonly property var control: tester.controls[index] ?? ({ name: "", pressed: false, tried: false })
                            width: Math.max(30, label.implicitWidth + 16)
                            height: 28
                            radius: 14
                            color: control.pressed ? Theme.accent : Theme.control
                            border.width: control.tried ? 2 : 1
                            border.color: control.pressed || control.tried ? Theme.accent : Theme.strokeStrong
                            Accessible.role: Accessible.StaticText
                            Accessible.name: control.tried ? i18nc("@info:tooltip a controller button that was pressed", "%1, works", control.name)
                                                           : control.name
                            Text {
                                id: label
                                anchors.centerIn: parent
                                text: parent.control.name
                                font: Theme.caption
                                color: parent.control.pressed ? Theme.textOnAccent
                                     : parent.control.tried ? Theme.textPrimary : Theme.textSecondary
                            }
                        }
                    }
                }
            }

            ExpanderRow {
                title: i18nc("@label", "Sticks")
                description: i18nc("@info", "Let go of them: each dot goes back to the middle.")
                visible: tester.sticks.length > 0
                Row {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    spacing: Theme.s4
                    Repeater {
                        model: tester.sticks.length
                        delegate: Rectangle {
                            id: field
                            required property int index
                            readonly property var stick: tester.sticks[index] ?? ({ name: "", x: 0, y: 0 })
                            width: 72
                            height: 72
                            radius: 36
                            color: Theme.control
                            border.width: 1
                            border.color: Theme.strokeStrong
                            Accessible.role: Accessible.StaticText
                            Accessible.name: stick.name
                            Rectangle {
                                readonly property real reach: (field.width - width) / 2
                                width: 14
                                height: 14
                                radius: 7
                                x: reach * (1 + field.stick.x)
                                y: reach * (1 + field.stick.y)
                                color: Theme.accent
                            }
                        }
                    }
                }
            }

            ExpanderRow {
                title: i18nc("@label", "Other controls")
                description: i18nc("@info", "Move them: each bar follows one of them.")
                visible: tester.bars.length > 0
                Column {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    spacing: 4
                    Repeater {
                        model: tester.bars.length
                        delegate: Rectangle {
                            required property int index
                            readonly property real value: tester.bars[index] ?? 0
                            width: 200
                            height: 6
                            radius: 3
                            color: Theme.control
                            border.width: 1
                            border.color: Theme.strokeControl
                            Rectangle {
                                x: parent.width / 2 * Math.min(1, 1 + parent.value)
                                width: Math.max(2, parent.width / 2 * Math.abs(parent.value))
                                height: parent.height
                                radius: 3
                                color: Theme.accent
                            }
                        }
                    }
                }
            }

            ExpanderRow {
                id: vibration
                property bool failed: false
                title: i18nc("@label", "Vibration")
                description: !rumble.available ? i18nc("@info", "This controller has no vibration that this PC can use.")
                           : failed ? i18nc("@info", "The controller did not answer. Connect it again, then try once more.")
                           : i18nc("@info", "Hold the controller, then choose one.")
                Row {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    spacing: Theme.s2
                    visible: rumble.available
                    Button {
                        text: i18nc("@action:button a vibration", "Strong")
                        onClicked: vibration.failed = !rumble.play(true)
                    }
                    Button {
                        text: i18nc("@action:button a vibration", "Light")
                        onClicked: vibration.failed = !rumble.play(false)
                    }
                }
            }

            ExpanderRow {
                title: i18nc("@label", "Start the test again")
                description: i18nc("@info", "Forget which buttons were pressed.")
                visible: tester.tried > 0
                Button {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    text: i18nc("@action:button", "Start again")
                    onClicked: tester.restart()
                }
            }
        }
    }

    SectionHeader { text: i18nc("@title:group", "Related settings") }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-bluetooth"
        iconFallback: "preferences-system-bluetooth"
        title: i18nc("@title settings page", "Bluetooth & devices")
        description: i18nc("@info", "Pair a wireless controller")
        target: "devices"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-game-mode"
        iconFallback: "applications-games"
        title: i18nc("@title settings page", "Game Mode")
        description: i18nc("@info", "Give the whole PC to the game you play")
        target: "gaming/game-mode"
    }
}
