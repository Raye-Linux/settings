// SPDX-License-Identifier: GPL-3.0-or-later
// A 3 px progress bar on a thin rail. Indeterminate: a glowing segment
// slides across every two seconds. `status` "caution" (paused) or
// "critical" (failed) colours it like Windows does. A look may draw a
// block in a frame instead of the line (Theme.progressStyle).
import QtQuick
import QtQuick.Templates as T

T.ProgressBar {
    id: control

    property string status: ""

    readonly property color barColor: !enabled ? Theme.textDisabled
                                    : status === "" ? Theme.accent : Theme.statusColor(status)

    readonly property real rounding: Theme.progressStyle === "block" ? Theme.radiusCheck : height / 2

    implicitWidth: 200
    implicitHeight: Theme.progressHeight
    Accessible.role: Accessible.ProgressBar
    Accessible.description: indeterminate ? "" : Math.round(position * 100) + " %"

    background: Item {
        implicitWidth: 200
        implicitHeight: Theme.progressHeight
        Rectangle {
            readonly property bool block: Theme.progressStyle === "block"
            width: parent.width
            height: block ? parent.height : 1
            anchors.verticalCenter: parent.verticalCenter
            radius: block ? Theme.radiusCheck : 0.5
            color: block ? Qt.alpha(Theme.strokeStrong, 0.25) : Theme.strokeStrong
        }
    }

    contentItem: Item {
        clip: true

        Rectangle {
            visible: !control.indeterminate
            width: control.visualPosition * parent.width
            x: control.mirrored ? parent.width - width : 0
            height: parent.height
            radius: control.rounding
            color: control.barColor
            // the light on the upper half of a glossy block
            Rectangle {
                visible: Theme.glossy && Theme.progressStyle === "block"
                width: parent.width
                height: parent.height / 2
                radius: parent.radius
                color: Qt.rgba(1, 1, 1, 0.28)
            }
            Behavior on width { NumberAnimation { duration: Theme.durationNormal; easing.type: Theme.easingEnter } }
        }

        Rectangle {
            id: segment
            visible: control.indeterminate
            width: parent.width * 0.4
            height: parent.height
            radius: control.rounding
            x: Theme.animationsOff ? parent.width * 0.3 : -width
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: Qt.alpha(control.barColor, 0) }
                GradientStop { position: 0.35; color: control.barColor }
                GradientStop { position: 0.75; color: control.status === "" ? Theme.accentGlowEnd : control.barColor }
                GradientStop { position: 1; color: Qt.alpha(control.barColor, 0) }
            }
            NumberAnimation on x {
                running: control.indeterminate && control.visible && !Theme.animationsOff
                from: -segment.width
                to: segment.parent.width
                duration: 2000
                loops: Animation.Infinite
                easing.type: Easing.InOutQuad
            }
        }
    }
}
