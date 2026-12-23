// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization: items in a row (those of the taskbar, the buttons of a
// window) that are dragged to a new place. With the keyboard, the arrows go
// from one item to the next and Ctrl with an arrow moves it. `moved` comes
// when the item is let go.
import QtQuick
import org.kde.kirigami as Kirigami
import org.raye.settings

Rectangle {
    id: bar

    // every item once, in any order; and the order they are in, first to last
    required property var items
    property var order: items
    // what each is called, and its icon: a name of the icon theme, or
    // "glyph:" and a name of Glyph.qml (or "square")
    required property var names
    required property var icons
    required property string label
    // items that are not shown where the order counts: they are pale
    property var hidden: []
    signal moved(var order)

    // what shows now: `order`, or the one being tried while an item is held
    property var shown: order
    onOrderChanged: shown = order

    readonly property int gap: Theme.s2
    readonly property real itemWidth: (width - 2 * gap - (shown.length - 1) * gap) / shown.length

    function place(id) {
        return gap + shown.indexOf(id) * (itemWidth + gap)
    }
    function withMoved(id, to) {
        const out = shown.filter(other => other !== id)
        out.splice(Math.max(0, Math.min(out.length, to)), 0, id)
        return out
    }
    function item(id) {
        for (let i = 0; i < chips.count; ++i) {
            if (chips.itemAt(i).modelData === id)
                return chips.itemAt(i)
        }
        return null
    }

    implicitWidth: 480
    implicitHeight: 64
    radius: Theme.radiusOverlay
    color: Theme.backdropSolid
    border.width: 1
    border.color: Theme.strokeSurface
    Accessible.role: Accessible.List
    Accessible.name: label

    Repeater {
        id: chips
        // always the same ones: an item keeps the focus when it moves
        model: bar.items

        delegate: Rectangle {
            id: chip
            required property string modelData
            objectName: "orderItem-" + modelData
            readonly property int place: bar.shown.indexOf(modelData)

            x: bar.place(modelData)
            y: bar.gap
            z: grip.drag.active ? 1 : 0
            width: bar.itemWidth
            height: bar.height - 2 * bar.gap
            radius: Theme.radiusControl
            color: grip.pressed ? Theme.controlPressed : grip.containsMouse ? Theme.controlHover : Theme.control
            border.width: 1
            border.color: grip.drag.active ? Theme.accent : Theme.strokeControl
            Behavior on x {
                enabled: !grip.drag.active
                NumberAnimation { duration: Theme.durationFast; easing.type: Theme.easingFast }
            }

            activeFocusOnTab: place === 0
            Accessible.role: Accessible.ListItem
            Accessible.focusable: true
            Accessible.name: i18nc("@label an item and its place in a row", "%1, %2 of %3", bar.names[modelData], place + 1, bar.shown.length)
                + (bar.hidden.includes(modelData) ? ", " + i18nc("@label an item of a row that is not shown", "hidden") : "")
            Accessible.description: i18nc("@info", "Press Ctrl with the left or right arrow key to move it")
            FocusRing { shown: chip.activeFocus && !grip.containsMouse }

            Keys.onPressed: event => {
                const step = event.key === Qt.Key_Left ? -1 : event.key === Qt.Key_Right ? 1 : 0
                const to = place + step
                if (step === 0 || to < 0 || to >= bar.shown.length)
                    return
                event.accepted = true
                if (event.modifiers & Qt.ControlModifier) {
                    bar.shown = bar.withMoved(modelData, to)
                    bar.moved(bar.shown)
                } else {
                    bar.item(bar.shown[to]).forceActiveFocus(Qt.TabFocusReason)
                }
            }

            Column {
                anchors.centerIn: parent
                opacity: bar.hidden.includes(chip.modelData) ? 0.4 : 1
                width: parent.width - 2 * Theme.s2
                spacing: Theme.s1
                Item {
                    readonly property string icon: bar.icons[chip.modelData]
                    readonly property bool drawn: icon.startsWith("glyph:")
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: Theme.iconSize
                    height: Theme.iconSize
                    Kirigami.Icon {
                        anchors.fill: parent
                        visible: !parent.drawn
                        source: parent.drawn ? "" : parent.icon
                    }
                    Glyph {
                        anchors.centerIn: parent
                        visible: parent.drawn && !square.visible
                        name: visible ? parent.icon.slice(6) : "minus"
                        size: 14
                    }
                    // the maximize button
                    Rectangle {
                        id: square
                        anchors.centerIn: parent
                        visible: parent.icon === "glyph:square"
                        width: 11
                        height: 11
                        radius: 1.5
                        color: "transparent"
                        border.width: 1.5
                        border.color: Theme.text
                    }
                }
                Text {
                    width: parent.width
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    text: bar.names[chip.modelData]
                    font: Theme.caption
                    color: Theme.text
                    Accessible.ignored: true
                }
            }

            MouseArea {
                id: grip
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: drag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                // the page does not scroll away under a dragged item
                preventStealing: true
                drag.target: chip
                drag.axis: Drag.XAxis
                drag.minimumX: bar.gap
                drag.maximumX: bar.width - bar.gap - chip.width
                onPressed: chip.forceActiveFocus(Qt.MouseFocusReason)
                onPositionChanged: {
                    if (!drag.active)
                        return
                    const to = Math.round((chip.x - bar.gap) / (bar.itemWidth + bar.gap))
                    if (to !== chip.place)
                        bar.shown = bar.withMoved(chip.modelData, to)
                }
                // the drag took the item out of its place: it goes to the new one
                function letGo(keep) {
                    const order = bar.shown
                    if (!keep)
                        bar.shown = bar.order
                    chip.x = Qt.binding(() => bar.place(chip.modelData))
                    if (keep && order.join() !== bar.order.join())
                        bar.moved(order)
                }
                onReleased: letGo(true)
                onCanceled: letGo(false)
            }
        }
    }
}
