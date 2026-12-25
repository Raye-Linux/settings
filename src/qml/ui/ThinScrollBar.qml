// SPDX-License-Identifier: GPL-3.0-or-later
// The page scroll bar: a 2 px line over the content while it scrolls,
// a 6 px thumb on a 12 px track when the pointer comes close. A look may
// keep a 12 px bar in sight instead (Theme.scrollStyle).
import QtQuick
import QtQuick.Templates as T

T.ScrollBar {
    id: bar

    readonly property bool wide: hovered || pressed
    // false where 12 px would cover the chosen row, in the list at the left
    property bool mayStay: true
    readonly property bool stays: mayStay && Theme.scrollStyle === "bar"

    implicitWidth: orientation === Qt.Vertical ? 12 : 200
    implicitHeight: orientation === Qt.Vertical ? 200 : 12
    padding: stays ? 0 : 2
    hoverEnabled: true
    minimumSize: 0.08
    visible: size < 1 && policy !== T.ScrollBar.AlwaysOff
    Accessible.role: Accessible.ScrollBar

    contentItem: Rectangle {
        readonly property real thickness: bar.stays ? 12 : bar.wide ? 6 : 2
        implicitWidth: bar.orientation === Qt.Vertical ? thickness : 100
        implicitHeight: bar.orientation === Qt.Vertical ? 100 : thickness
        radius: bar.stays ? Theme.radiusCheck : thickness / 2
        color: bar.stays ? (bar.pressed ? Theme.textSecondary : bar.hovered ? Theme.textTertiary : Qt.alpha(Theme.textTertiary, 0.55))
             : bar.wide ? Theme.textSecondary : Qt.alpha(Theme.textTertiary, 0.5)
        opacity: bar.active || bar.wide || bar.stays ? 1 : 0
        Loader {
            active: bar.stays && Theme.glossy
            anchors.fill: parent
            sourceComponent: GlossFace { face: Theme.face(false, true, bar.hovered, bar.pressed); radius: Theme.radiusCheck }
        }
        Behavior on opacity { NumberAnimation { duration: bar.active ? Theme.durationFaster : Theme.durationSlow } }
        Behavior on implicitWidth { NumberAnimation { duration: Theme.durationFast } }
        Behavior on implicitHeight { NumberAnimation { duration: Theme.durationFast } }
    }

    background: Rectangle {
        radius: bar.stays ? 0 : 6
        color: bar.stays ? Qt.alpha(Theme.textTertiary, 0.12) : Qt.alpha(Theme.night ? "#1a191f" : "#fbfbfc", 0.7)
        opacity: bar.stays || bar.wide ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.durationFast } }
    }
}
