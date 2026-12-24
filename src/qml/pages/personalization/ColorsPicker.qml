// SPDX-License-Identifier: GPL-3.0-or-later
// The accent colour picker of Personalization > Colors: a preview that
// follows every move, the colour field with its hue bar, the code of the
// colour, a dropper for the screen, and three lines of ready colours (the
// last ones used, those of the background picture, Raye's own). The
// desktop takes the colour when the person lets go.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

ColumnLayout {
    id: picker

    // the accent in use
    property color accent
    // Raye's own colours
    property var ready: []
    // the background, for its colours and the preview
    property url picture
    property color background: Theme.backdropSolid
    // the accent is applied: picked by hand
    signal picked(color color)

    // the colour being mixed, until it is applied
    property color draft: accent
    // the colours to go back to, the last one at the end
    property var before: []
    // the last one asked for: applying takes a moment, accent follows
    property color asked: accent
    readonly property bool hard: tools.hardToSee(draft, Theme.night)
    // the screen gave no colour
    property bool noAnswer: false
    readonly property bool wide: width >= 620

    spacing: Theme.s5

    onAccentChanged: {
        asked = Qt.color(accent.toString())
        draft = asked
        mixer.show(accent)
    }
    Component.onCompleted: {
        asked = Qt.color(accent.toString())
        draft = asked
        mixer.show(accent)
    }

    function use(color, keepBefore) {
        const c = Qt.color(color)
        draft = c
        mixer.show(c)
        if (Qt.colorEqual(c, asked))
            return
        if (keepBefore !== false)
            before = before.concat([Qt.color(asked.toString())]).slice(-20)
        asked = c
        tools.addRecent(c)
        picked(c)
    }

    AccentColors {
        id: tools
        picture: picker.picture
        onPicked: (color) => picker.use(color)
        onPickFailed: picker.noAnswer = true
    }

    GridLayout {
        Layout.fillWidth: true
        columns: picker.wide ? 2 : 1
        columnSpacing: Theme.s7
        rowSpacing: Theme.s5

        ColorsField {
            id: mixer
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignTop
            fieldHeight: 210
            onMoved: picker.draft = color
            onSettled: picker.use(color)
        }

        ColumnLayout {
            Layout.preferredWidth: 300
            Layout.maximumWidth: 300
            Layout.alignment: Qt.AlignTop
            spacing: Theme.s4
            ColorsPreview {
                Layout.fillWidth: true
                accent: picker.draft
                image: picker.picture
                color: picker.background
            }
            // long words of a language go to a second line, the code stays whole
            Flow {
                Layout.fillWidth: true
                spacing: Theme.s3
                TextMetrics { id: longestCode; font: code.font; text: "#DDDDDD" }
                TextField {
                    id: code
                    objectName: "hexField"
                    width: Math.ceil(longestCode.advanceWidth) + leftPadding + rightPadding + 4
                    clearButtonEnabled: false
                    maximumLength: 7
                    text: picker.draft.toString().toUpperCase()
                    Accessible.name: i18nc("@label:textbox", "Code of the color, for example #2672D9")
                    // typing breaks the binding: it comes back with the next colour
                    onTextEdited: {
                        const c = tools.fromText(text)
                        if (c.valid && text.replace("#", "").length === 6)
                            mixer.show(c)
                    }
                    function take() {
                        const c = tools.fromText(text)
                        if (c.valid)
                            picker.use(c)
                        text = Qt.binding(() => picker.draft.toString().toUpperCase())
                    }
                    onAccepted: take()
                    onActiveFocusChanged: if (!activeFocus) take()
                }
                Button {
                    objectName: "dropper"
                    visible: tools.canPickFromScreen
                    enabled: !tools.picking
                    text: tools.picking ? i18nc("@action:button", "Click a color…") : i18nc("@action:button", "Pick from screen")
                    onClicked: {
                        picker.noAnswer = false
                        tools.pickFromScreen()
                    }
                }
                Button {
                    objectName: "undoColor"
                    text: i18nc("@action:button", "Undo")
                    enabled: picker.before.length > 0
                    onClicked: {
                        const last = picker.before[picker.before.length - 1]
                        picker.before = picker.before.slice(0, -1)
                        picker.use(last, false)
                    }
                }
            }
        }
    }

    InfoBar {
        objectName: "noAnswer"
        Layout.fillWidth: true
        open: picker.noAnswer
        severity: "error"
        message: i18nc("@info", "The color of the screen could not be read. Mix it here or type its code.")
    }

    InfoBar {
        objectName: "readability"
        Layout.fillWidth: true
        open: picker.hard
        closable: false
        severity: "warning"
        message: Theme.night ? i18nc("@info", "Links and buttons of this color are hard to read on dark windows.")
                             : i18nc("@info", "Links and buttons of this color are hard to read on light windows.")
        Button {
            objectName: "useReadable"
            text: i18nc("@action:button", "Use a clearer shade")
            onClicked: picker.use(tools.readable(picker.draft, Theme.night))
        }
    }

    ColorsRow {
        objectName: "recentColors"
        Layout.fillWidth: true
        title: i18nc("@title:group", "Recent colors")
        colors: tools.recent
        current: picker.draft
        onPicked: (color) => picker.use(color)
    }
    ColorsRow {
        objectName: "pictureColors"
        Layout.fillWidth: true
        title: i18nc("@title:group", "From your background")
        colors: tools.pictureColors
        current: picker.draft
        onPicked: (color) => picker.use(color)
    }
    ColorsRow {
        objectName: "readyColors"
        Layout.fillWidth: true
        title: i18nc("@title:group", "Raye colors")
        colors: picker.ready
        current: picker.draft
        onPicked: (color) => picker.use(color)
    }
}
