// SPDX-License-Identifier: GPL-3.0-or-later
// A line of round colours under a small title; it wraps. The one in use
// has a ring and a check. Every colour is a Tab stop, the arrow keys go
// from one to the next.
import QtQuick
import QtQuick.Templates as T
import org.raye.settings

Column {
    id: row

    property string title
    property var colors: []
    property color current
    property int dot: 34
    signal picked(color color)

    spacing: Theme.s3
    visible: colors.length > 0

    function same(a, b) {
        return Math.abs(a.r - b.r) + Math.abs(a.g - b.g) + Math.abs(a.b - b.b) < 0.02
    }

    Text {
        text: row.title
        font: Theme.caption
        color: Theme.textSecondary
    }
    Flow {
        width: parent.width
        spacing: Theme.s3
        Repeater {
            id: dots
            model: row.colors
            T.AbstractButton {
                id: button
                required property var modelData
                required property int index
                readonly property color paint: modelData
                readonly property bool chosen: row.same(paint, row.current)
                objectName: "colorDot"
                width: row.dot
                height: row.dot
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                Accessible.role: Accessible.RadioButton
                Accessible.name: i18nc("@option:radio a color, by its code", "%1, color %2", row.title, paint.toString())
                Accessible.checkable: true
                Accessible.checked: chosen
                onClicked: row.picked(paint)
                Keys.onRightPressed: dots.itemAt(Math.min(dots.count - 1, index + 1)).forceActiveFocus(Qt.TabFocusReason)
                Keys.onLeftPressed: dots.itemAt(Math.max(0, index - 1)).forceActiveFocus(Qt.BacktabFocusReason)
                contentItem: Item {
                    Rectangle {
                        anchors.centerIn: parent
                        width: button.chosen ? parent.width - 10 : button.hovered ? parent.width : parent.width - 4
                        height: width
                        radius: width / 2
                        color: button.paint
                        border.width: 1
                        border.color: Theme.night ? "#26ffffff" : "#26000000"
                        Behavior on width { NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingFast } }
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        visible: button.chosen
                        color: "transparent"
                        border.width: 2
                        border.color: button.paint
                    }
                    Glyph {
                        anchors.centerIn: parent
                        visible: button.chosen
                        name: "check"
                        size: 13
                        weight: 2
                        color: Theme.contrast("#ffffff", button.paint) >= 3 ? "#ffffff" : "#17151c"
                    }
                    FocusRing { shown: button.visualFocus }
                }
            }
        }
    }
}
