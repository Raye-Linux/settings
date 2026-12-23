// SPDX-License-Identifier: GPL-3.0-or-later
// What an accent colour looks like in use, before it is applied: a small
// window with a folder, a switch and buttons, and the taskbar under it.
import QtQuick
import org.raye.settings

Item {
    id: preview

    property color accent
    property url image
    property color color: Theme.backdropSolid
    readonly property bool night: Theme.night
    readonly property var shades: Theme.deriveAccent(accent, night)

    implicitWidth: 300
    implicitHeight: 196
    Accessible.role: Accessible.Graphic
    Accessible.name: i18nc("@info", "Preview of this color on a window, a folder and the taskbar")

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusOverlay
        color: preview.color
        clip: true
        Image {
            anchors.fill: parent
            visible: preview.image.toString() !== ""
            source: preview.image
            sourceSize.width: 600
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }
        Rectangle {
            x: 18
            y: 14
            width: parent.width - 36
            height: 136
            radius: Theme.radiusControl
            color: preview.night ? "#212026" : "#ffffff"
            border.width: 1
            border.color: Theme.strokeSurface

            // a folder in the accent
            Item {
                x: 16
                y: 16
                width: 52
                height: 42
                Rectangle { x: 0; y: 0; width: 24; height: 12; radius: 4; color: Qt.darker(preview.accent, 1.25) }
                Rectangle { x: 0; y: 5; width: 52; height: 37; radius: 5; color: Qt.darker(preview.accent, 1.25) }
                Rectangle { x: 0; y: 11; width: 52; height: 31; radius: 5; color: preview.accent }
            }
            Column {
                x: 84
                y: 20
                spacing: 6
                Text {
                    text: i18nc("@info sample text in a preview", "Pictures")
                    font: Theme.bodyStrong
                    color: Theme.text
                    Accessible.ignored: true
                }
                Text {
                    text: i18nc("@info sample link in a preview", "Open folder")
                    font: Theme.caption
                    color: preview.shades.text
                    Accessible.ignored: true
                }
            }
            // a switch that is on
            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: 16
                y: 24
                width: 40
                height: 20
                radius: 10
                color: preview.accent
                Rectangle { x: 23; y: 3; width: 14; height: 14; radius: 7; color: preview.shades.onAccent }
            }
            Row {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 14
                spacing: 8
                Repeater {
                    model: [i18nc("@action:button sample in a preview", "Open"), i18nc("@action:button sample in a preview", "Cancel")]
                    Rectangle {
                        required property string modelData
                        required property int index
                        width: Math.max(72, label.implicitWidth + 24)
                        height: 28
                        radius: Theme.radiusControl
                        color: index === 0 ? preview.accent : Theme.control
                        border.width: index === 0 ? 0 : 1
                        border.color: Theme.strokeControl
                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: parent.modelData
                            font: Theme.body
                            color: parent.index === 0 ? preview.shades.onAccent : Theme.text
                            Accessible.ignored: true
                        }
                    }
                }
            }
        }
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 32
            color: preview.night ? "#db131217" : "#dbf5f4f7"
            Row {
                anchors.centerIn: parent
                spacing: 12
                Repeater {
                    model: 4
                    Item {
                        required property int index
                        width: 18
                        height: 22
                        Rectangle {
                            width: 18
                            height: 18
                            radius: 4
                            color: parent.index === 0 ? preview.accent : Qt.alpha(Theme.text, 0.3)
                        }
                        Rectangle {
                            visible: parent.index === 1
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            width: 12
                            height: 3
                            radius: 1.5
                            color: preview.accent
                        }
                    }
                }
            }
        }
    }
    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusOverlay
        color: "transparent"
        border.width: 1
        border.color: Theme.strokeSurface
    }
}
