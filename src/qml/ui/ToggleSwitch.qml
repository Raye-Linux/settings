// SPDX-License-Identifier: GPL-3.0-or-later
// The on/off switch: a 40 x 20 track, a knob that grows on hover and
// slides across in 167 ms, the accent gradient when on. Space toggles.
// A look may draw a pill of lines or a check box (Theme.switchStyle); the
// place it takes stays the same.
import QtQuick
import QtQuick.Templates as T

T.AbstractButton {
    id: control

    // a card that holds the switch shows its hover and press here
    property bool externalHover: false
    property bool externalPress: false
    // for the gallery: "hover", "pressed" or "focus" shown at rest
    property string previewState: ""

    readonly property bool showHover: enabled && (hovered || externalHover || previewState === "hover")
    readonly property bool showPressed: enabled && (down || externalPress || previewState === "pressed")

    checkable: true
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    implicitWidth: Theme.toggleWidth
    implicitHeight: Theme.toggleHeight
    padding: 0

    Accessible.role: Accessible.CheckBox
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: checked

    indicator: null
    contentItem: null

    background: Item {
        implicitWidth: Theme.toggleWidth
        implicitHeight: Theme.toggleHeight

        Loader {
            active: Theme.switchStyle === "check"
            anchors.right: parent.right
            sourceComponent: checkBox
        }
        Glow {
            visible: track.visible && control.checked && control.enabled && control.showHover
            radius: height / 2
            spread: 6
        }
        Rectangle {
            id: track
            readonly property bool lines: Theme.switchStyle === "outline"
            visible: Theme.switchStyle !== "check"
            anchors.fill: parent
            radius: height / 2
            border.width: control.checked ? 0 : lines ? 2 : 1
            border.color: !control.enabled ? Theme.textDisabled : lines ? Theme.text : Theme.strokeStrong
            color: control.checked ? "transparent"
                 : control.showPressed ? Theme.controlPressed
                 : control.showHover ? Theme.controlHover : Theme.controlPressed
            gradient: control.checked ? onGradient : null
            Behavior on color { ColorAnimation { duration: Theme.durationFaster } }

            Gradient {
                id: onGradient
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: !control.enabled ? Theme.accentDisabled
                                                   : control.showPressed ? Theme.accentPressed
                                                   : control.showHover ? Theme.accentHover : Theme.accent }
                GradientStop { position: 1; color: !control.enabled ? Theme.accentDisabled
                                                   : Theme.mix(control.showHover ? Theme.accentHover : Theme.accent,
                                                               Theme.accentGlowEnd, 0.55) }
            }
        }

        Rectangle {
            id: knob
            visible: track.visible
            readonly property real size: track.lines ? 10 : control.showHover && !control.showPressed ? Theme.toggleKnobHover : Theme.toggleKnob
            width: control.showPressed && !track.lines ? 17 : size
            height: control.showPressed && !track.lines ? 14 : size
            radius: height / 2
            anchors.verticalCenter: parent.verticalCenter
            // 4 px from the end at rest, 3 px when it grows
            x: {
                const margin = (Theme.toggleHeight - height) / 2
                const onRight = control.checked !== control.mirrored
                return onRight ? parent.width - width - margin : margin
            }
            color: control.checked ? (control.enabled ? Theme.textOnAccent : Theme.textDisabled)
                                   : (!control.enabled ? Theme.textDisabled : track.lines ? Theme.text : Theme.textSecondary)
            Behavior on x { NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingFast } }
            Behavior on width { NumberAnimation { duration: Theme.durationFaster } }
            Behavior on height { NumberAnimation { duration: Theme.durationFaster } }
        }

        FocusRing {
            shown: control.visualFocus || control.previewState === "focus"
            radius: track.visible ? Theme.toggleHeight / 2 : Theme.radiusCheck
        }
    }

    Component {
        id: checkBox
        Rectangle {
            objectName: "checkBox"
            readonly property var face: Theme.glossy ? Theme.face(false, control.enabled, control.showHover, control.showPressed) : null
            width: Theme.toggleHeight
            height: Theme.toggleHeight
            radius: Theme.radiusCheck
            color: !control.enabled ? Theme.controlDisabled : control.showPressed ? Theme.controlPressed : Theme.inputActive
            border.width: 1
            border.color: !control.enabled ? Theme.textDisabled
                        : control.showHover ? Theme.accent : face && !Theme.night ? face.border : Theme.strokeStrong
            Glyph {
                visible: control.checked
                anchors.centerIn: parent
                name: "check"
                size: 14
                weight: 2.5
                color: control.enabled ? Theme.accentText : Theme.textDisabled
            }
        }
    }
}
