// SPDX-License-Identifier: GPL-3.0-or-later
// The preview of Personalization > Shapes: a window with a list and two
// buttons, a menu over it and the taskbar, drawn with the corners, the
// transparency and the density in use, over the real background.
import QtQuick
import org.raye.settings

Item {
    id: preview

    property url image
    property color color: Theme.backdropSolid
    // the ShapesSettings of the page
    required property var shapes
    // "Transparency effects" is on: surfaces are see-through
    property bool transparent: true

    readonly property real corner: shapes.corners / 100
    readonly property real surface: transparent ? shapes.opacity / 100 : 1
    readonly property int row: shapes.density === "compact" ? 19 : shapes.density === "roomy" ? 29 : 24
    readonly property color sheet: Theme.night ? "#212026" : "#ffffff"

    implicitHeight: 232
    Accessible.role: Accessible.Graphic
    Accessible.name: i18nc("@info", "Preview of a window, a menu and the taskbar with these shapes")

    component Bar: Rectangle {
        height: 5
        radius: 2.5
        color: Qt.alpha(Theme.text, 0.32)
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusOverlay
        color: preview.color
        clip: true

        Image {
            anchors.fill: parent
            visible: preview.image.toString() !== ""
            source: preview.image
            sourceSize.width: 1000
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
        }

        Rectangle {
            id: win
            x: Math.round(parent.width * 0.09)
            y: 18
            width: Math.min(360, parent.width * 0.52)
            height: 158
            radius: 8 * preview.corner
            // a whole window stays more solid than a menu
            color: Qt.alpha(preview.sheet, preview.transparent ? 0.5 + preview.surface / 2 : 1)
            border.width: 1
            border.color: Theme.strokeSurface
            Column {
                x: 12
                y: 12
                width: parent.width - 24
                Repeater {
                    model: 3
                    Rectangle {
                        required property int index
                        width: parent.width
                        height: preview.row
                        radius: 4 * preview.corner
                        color: index === 0 ? Qt.alpha(Theme.accent, 0.22) : "transparent"
                        Rectangle {
                            x: 6
                            anchors.verticalCenter: parent.verticalCenter
                            width: 12
                            height: 12
                            radius: 3 * preview.corner
                            color: Qt.alpha(Theme.text, 0.32)
                        }
                        Bar {
                            x: 26
                            anchors.verticalCenter: parent.verticalCenter
                            width: [118, 86, 140][parent.index]
                        }
                    }
                }
            }
            Row {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 12
                spacing: 8
                Repeater {
                    model: 2
                    Rectangle {
                        required property int index
                        width: 68
                        height: preview.row + 2
                        radius: 4 * preview.corner
                        color: index === 0 ? Theme.accent : Qt.alpha(Theme.text, 0.1)
                        Bar {
                            anchors.centerIn: parent
                            width: 34
                            color: index === 0 ? Theme.textOnAccent : Qt.alpha(Theme.text, 0.5)
                        }
                    }
                }
            }
        }

        Rectangle {
            x: win.x + win.width - 34
            y: 40
            width: 158
            height: 4 * preview.row + 8
            radius: 8 * preview.corner
            color: Qt.alpha(preview.sheet, preview.surface)
            border.width: 1
            border.color: Theme.strokeSurface
            Column {
                x: 4
                y: 4
                width: parent.width - 8
                Repeater {
                    model: 4
                    Rectangle {
                        required property int index
                        width: parent.width
                        height: preview.row
                        radius: 4 * preview.corner
                        color: index === 1 ? Qt.alpha(Theme.text, 0.1) : "transparent"
                        Bar {
                            x: 12
                            anchors.verticalCenter: parent.verticalCenter
                            width: [72, 96, 60, 84][parent.index]
                        }
                    }
                }
            }
        }

        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 34
            color: Qt.alpha(Theme.night ? "#131217" : "#f5f4f7", preview.surface)
            Row {
                anchors.centerIn: parent
                spacing: 10
                Repeater {
                    model: 5
                    Rectangle {
                        required property int index
                        width: 18
                        height: 18
                        radius: 4 * preview.corner
                        color: index === 0 ? Theme.accent : Qt.alpha(Theme.text, 0.3)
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
