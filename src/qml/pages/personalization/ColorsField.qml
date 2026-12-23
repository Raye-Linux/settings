// SPDX-License-Identifier: GPL-3.0-or-later
// A large field to mix a colour in: how strong it is from left to right,
// how light from bottom to top, and a bar under it for the hue. Click or
// drag, or use the arrow keys (Shift for larger steps). moved() comes
// while it changes, settled() once the person lets go.
import QtQuick
import org.raye.settings

Column {
    id: mixer

    property real hue: 0.72
    property real strength: 0.76
    property real light: 1
    readonly property color color: Qt.hsva(hue, strength, light, 1)
    property int fieldHeight: 200

    signal moved()
    signal settled()

    spacing: Theme.s4

    // shows a colour from elsewhere; a grey keeps the hue of before
    function show(color) {
        const c = Qt.color(color)
        if (Qt.colorEqual(c, mixer.color))
            return
        if (c.hsvSaturation > 0.005 && c.hsvHue >= 0)
            hue = c.hsvHue
        strength = c.hsvSaturation
        light = c.hsvValue
    }
    function clamp(v) { return Math.max(0, Math.min(1, v)) }
    function percent(v) { return i18nc("@item a level in percent", "%1%", Math.round(v * 100)) }

    // keys come one by one: the choice settles when they stop
    Timer {
        id: keysDone
        interval: 400
        onTriggered: mixer.settled()
    }
    function byKey() {
        mixer.moved()
        keysDone.restart()
    }

    Item {
        id: field
        objectName: "colorField"
        width: parent.width
        height: mixer.fieldHeight
        activeFocusOnTab: true
        property bool byKeyboard: false
        onActiveFocusChanged: if (!activeFocus) byKeyboard = false

        Accessible.role: Accessible.Slider
        Accessible.focusable: true
        Accessible.name: i18nc("@label:slider a color", "Strength and lightness")
        Accessible.description: i18nc("@info:tooltip", "Strength %1, lightness %2. Left and Right change the strength, Up and Down the lightness.",
                                      mixer.percent(mixer.strength), mixer.percent(mixer.light))

        Keys.onPressed: (event) => {
            const step = event.modifiers & Qt.ShiftModifier ? 0.1 : 0.02
            switch (event.key) {
            case Qt.Key_Left: mixer.strength = mixer.clamp(mixer.strength - step); break
            case Qt.Key_Right: mixer.strength = mixer.clamp(mixer.strength + step); break
            case Qt.Key_Up: mixer.light = mixer.clamp(mixer.light + step); break
            case Qt.Key_Down: mixer.light = mixer.clamp(mixer.light - step); break
            default: return
            }
            field.byKeyboard = true
            event.accepted = true
            mixer.byKey()
        }
        Keys.onReleased: (event) => { if (event.key === Qt.Key_Tab || event.key === Qt.Key_Backtab) field.byKeyboard = true }

        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusControl
            color: Qt.hsva(mixer.hue, 1, 1, 1)
        }
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusControl
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0; color: "#ffffffff" }
                GradientStop { position: 1; color: "#00ffffff" }
            }
        }
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusControl
            gradient: Gradient {
                GradientStop { position: 0; color: "#00000000" }
                GradientStop { position: 1; color: "#ff000000" }
            }
        }
        // a line of its own: one with a gradient leaves the edge bright
        Rectangle {
            anchors.fill: parent
            radius: Theme.radiusControl
            color: "transparent"
            border.width: 1
            border.color: Theme.strokeSurface
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            cursorShape: Qt.CrossCursor
            function take(mouse) {
                mixer.strength = mixer.clamp(mouse.x / width)
                mixer.light = mixer.clamp(1 - mouse.y / height)
                mixer.moved()
            }
            onPressed: (mouse) => { field.byKeyboard = false; field.forceActiveFocus(Qt.MouseFocusReason); take(mouse) }
            onPositionChanged: (mouse) => { if (pressed) take(mouse) }
            onReleased: mixer.settled()
        }
        Rectangle {
            x: mixer.strength * field.width - width / 2
            y: (1 - mixer.light) * field.height - height / 2
            width: 22
            height: 22
            radius: 11
            color: mixer.color
            border.width: 3
            border.color: "#ffffff"
            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                radius: 12
                color: "transparent"
                border.width: 1
                border.color: "#73000000"
            }
        }
        FocusRing { shown: field.activeFocus && field.byKeyboard }
    }

    Item {
        id: hueBar
        objectName: "hueBar"
        width: parent.width
        height: 20
        activeFocusOnTab: true
        property bool byKeyboard: false
        onActiveFocusChanged: if (!activeFocus) byKeyboard = false

        Accessible.role: Accessible.Slider
        Accessible.focusable: true
        Accessible.name: i18nc("@label:slider the hue of a color", "Hue")
        Accessible.description: i18nc("@info:tooltip a hue on the color wheel", "%1 of 360", Math.round(mixer.hue * 360))

        Keys.onPressed: (event) => {
            const step = (event.modifiers & Qt.ShiftModifier ? 15 : 3) / 360
            if (event.key === Qt.Key_Left || event.key === Qt.Key_Down)
                mixer.hue = mixer.clamp(mixer.hue - step)
            else if (event.key === Qt.Key_Right || event.key === Qt.Key_Up)
                mixer.hue = mixer.clamp(mixer.hue + step)
            else
                return
            hueBar.byKeyboard = true
            event.accepted = true
            mixer.byKey()
        }

        Rectangle {
            anchors.fill: parent
            anchors.topMargin: 3
            anchors.bottomMargin: 3
            radius: height / 2
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0 / 6; color: "#ff0000" }
                GradientStop { position: 1 / 6; color: "#ffff00" }
                GradientStop { position: 2 / 6; color: "#00ff00" }
                GradientStop { position: 3 / 6; color: "#00ffff" }
                GradientStop { position: 4 / 6; color: "#0000ff" }
                GradientStop { position: 5 / 6; color: "#ff00ff" }
                GradientStop { position: 6 / 6; color: "#ff0000" }
            }
        }
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function take(mouse) {
                mixer.hue = mixer.clamp(mouse.x / width)
                mixer.moved()
            }
            onPressed: (mouse) => { hueBar.byKeyboard = false; hueBar.forceActiveFocus(Qt.MouseFocusReason); take(mouse) }
            onPositionChanged: (mouse) => { if (pressed) take(mouse) }
            onReleased: mixer.settled()
        }
        Rectangle {
            x: mixer.hue * (hueBar.width - width)
            width: 20
            height: 20
            radius: 10
            color: Qt.hsva(mixer.hue, 1, 1, 1)
            border.width: 3
            border.color: "#ffffff"
            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                radius: 11
                color: "transparent"
                border.width: 1
                border.color: "#73000000"
            }
        }
        FocusRing { shown: hueBar.activeFocus && hueBar.byKeyboard }
    }
}
