// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Title bars and borders: where the buttons of a window
// sit, their order and their shape, and the line around the window. Every
// open window follows at once, this one too.
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "Title bars and borders") }]

    WindowFrames { id: frames }
    MyLook { id: myLook }
    AppearanceSettings { id: appearance }

    PlasmaOnlyNote {}

    SectionHeader { text: i18nc("@title:group", "Buttons") }

    ComboCard {
        Layout.fillWidth: true
        objectName: "sideChoice"
        visible: !Router.onHyprland
        iconName: "org.raye.settings-window-frames"
        iconFallback: "preferences-system-windows"
        title: i18n("Side of the buttons")
        description: i18nc("@info", "Where minimize, maximize and close sit on a window")
        searchId: "button-side"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox side of the window", "Right"), value: "right" },
                { text: i18nc("@item:inlistbox side of the window", "Left"), value: "left" }]
        currentIndex: Math.max(0, indexOfValue(frames.side))
        onActivated: (index) => {
            myLook.remember("windows")
            frames.side = model[index].value
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(frames.side)))
        }
    }

    Expander {
        Layout.fillWidth: true
        visible: !Router.onHyprland
        expanded: true
        searchId: "button-order"
        iconName: "org.raye.settings-window-frames"
        iconFallback: "preferences-system-windows"
        title: i18n("Order of the buttons")
        description: i18nc("@info", "Drag a button to its new place")

        OrderStrip {
            objectName: "buttonOrder"
            Layout.fillWidth: true
            Layout.leftMargin: Theme.cardTextLeft
            Layout.rightMargin: Theme.cardPadding
            Layout.topMargin: Theme.cardPadding
            Layout.bottomMargin: Theme.cardPadding
            label: i18n("Order of the buttons")
            items: ["minimize", "maximize", "close"]
            hidden: ["minimize", "maximize"].filter(name => !frames.shownButtons.includes(name))
            names: ({
                minimize: i18nc("@label a button of a window", "Minimize"),
                maximize: i18nc("@label a button of a window", "Maximize"),
                close: i18nc("@label a button of a window", "Close")
            })
            icons: ({ minimize: "glyph:minus", maximize: "glyph:square", close: "glyph:close" })
            order: frames.order
            onMoved: order => {
                myLook.remember("windows")
                frames.order = order
            }
        }
        ExpanderRow {
            searchId: "show-minimize"
            title: i18n("Show Minimize")
            ToggleSwitch {
                objectName: "showMinimize"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                checked: frames.shownButtons.includes("minimize")
                Accessible.name: i18n("Show Minimize")
                onToggled: {
                    myLook.remember("windows")
                    frames.showButton("minimize", checked)
                    checked = Qt.binding(() => frames.shownButtons.includes("minimize"))
                }
            }
        }
        ExpanderRow {
            searchId: "show-maximize"
            title: i18n("Show Maximize")
            ToggleSwitch {
                objectName: "showMaximize"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                checked: frames.shownButtons.includes("maximize")
                Accessible.name: i18n("Show Maximize")
                onToggled: {
                    myLook.remember("windows")
                    frames.showButton("maximize", checked)
                    checked = Qt.binding(() => frames.shownButtons.includes("maximize"))
                }
            }
        }
    }

    ComboCard {
        Layout.fillWidth: true
        objectName: "buttonStyleChoice"
        visible: !Router.onHyprland && frames.rayeFrames
        iconName: "org.raye.settings-themes"
        iconFallback: "preferences-desktop-theme-global"
        title: i18n("Button style")
        description: i18nc("@info", "Automatic follows the desktop style")
        searchId: "button-style"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox style of the window buttons", "Automatic"), value: "auto" },
                { text: i18nc("@item:inlistbox style of the window buttons", "Wide"), value: "wide" },
                { text: i18nc("@item:inlistbox style of the window buttons", "Round"), value: "round" },
                { text: i18nc("@item:inlistbox style of the window buttons", "Colored dots"), value: "dots" },
                { text: i18nc("@item:inlistbox style of the window buttons", "Glass"), value: "glass" }]
        currentIndex: Math.max(0, indexOfValue(frames.buttonStyle))
        onActivated: (index) => {
            myLook.remember("windows")
            frames.buttonStyle = model[index].value
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(frames.buttonStyle)))
        }
    }

    ComboCard {
        Layout.fillWidth: true
        objectName: "buttonSizeChoice"
        visible: !Router.onHyprland && frames.rayeFrames
        iconName: "org.raye.settings-window-frames"
        iconFallback: "preferences-system-windows"
        title: i18n("Size of the buttons")
        description: i18nc("@info", "Medium is the size of the button style")
        searchId: "button-size"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox size of the window buttons", "Small"), value: "small" },
                { text: i18nc("@item:inlistbox size of the window buttons", "Medium"), value: "medium" },
                { text: i18nc("@item:inlistbox size of the window buttons", "Large"), value: "large" }]
            .concat(frames.size === "custom" ? [{ text: i18nc("@item:inlistbox size of the window buttons", "My size"), value: "custom" }] : [])
        currentIndex: Math.max(0, model.findIndex(size => size.value === frames.size))
        onActivated: (index) => {
            myLook.remember("windows")
            frames.size = model[index].value
            currentIndex = Qt.binding(() => Math.max(0, model.findIndex(size => size.value === frames.size)))
        }
    }

    component SizeRow: ExpanderRow {
        id: row
        required property int from
        required property int to
        required property int size
        property alias slider: control
        signal chosen(int size)
        description: i18nc("@info", "%1 px", size)
        Slider {
            id: control
            objectName: row.searchId + "Slider"
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            width: Theme.sliderWidth
            from: row.from
            to: row.to
            stepSize: 1
            snapMode: Slider.SnapAlways
            value: row.size
            Accessible.name: row.title
            onMoved: row.chosen(Math.round(value))
        }
    }

    Expander {
        Layout.fillWidth: true
        visible: !Router.onHyprland && frames.rayeFrames
        searchId: "exact-sizes"
        iconName: "org.raye.settings-window-frames"
        iconFallback: "preferences-system-windows"
        title: i18n("Exact sizes")
        description: i18nc("@info", "Width, height and sign of the buttons, height of the title bar")

        SizeRow {
            searchId: "button-width"
            title: i18n("Button width")
            from: 16
            to: 80
            size: frames.buttonWidth
            onChosen: size => {
                myLook.remember("windows")
                frames.buttonWidth = size
            }
        }
        SizeRow {
            searchId: "button-height"
            title: i18n("Button height")
            from: 10
            to: 48
            size: frames.buttonHeight
            onChosen: size => {
                myLook.remember("windows")
                frames.buttonHeight = size
            }
        }
        SizeRow {
            searchId: "sign-size"
            title: i18n("Size of the sign")
            from: 6
            to: 20
            size: frames.signSize
            onChosen: size => {
                myLook.remember("windows")
                frames.signSize = size
            }
        }
        SizeRow {
            searchId: "title-bar-height"
            title: i18n("Title bar height")
            from: 24
            to: 56
            size: frames.titleBarHeight
            onChosen: size => {
                myLook.remember("windows")
                frames.titleBarHeight = size
            }
        }
    }

    Expander {
        Layout.fillWidth: true
        visible: !Router.onHyprland && frames.rayeFrames
        searchId: "close-button"
        iconName: "org.raye.settings-colors"
        iconFallback: "preferences-desktop-color"
        title: i18n("Close button")
        description: i18nc("@info", "Its width and its color")

        ExpanderRow {
            searchId: "wide-close"
            title: i18n("Wider than the others")
            enabled: frames.drawnStyle === "wide" || frames.drawnStyle === "glass"
            ToggleSwitch {
                objectName: "wideClose"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                checked: frames.wideClose
                Accessible.name: i18n("Wider than the others")
                onToggled: {
                    myLook.remember("windows")
                    frames.wideClose = checked
                    checked = Qt.binding(() => frames.wideClose)
                }
            }
        }
        ExpanderRow {
            searchId: "close-color"
            title: i18n("Close button color")
            ComboBox {
                objectName: "closeColorChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                model: [i18nc("@item:inlistbox color of the close button", "Red"),
                        i18nc("@item:inlistbox color of the close button", "My color")]
                currentIndex: frames.ownCloseColor ? 0 : 1
                Accessible.name: i18n("Close button color") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("windows")
                    frames.ownCloseColor = index === 0
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.cardTextLeft
            Layout.rightMargin: Theme.cardPadding
            Layout.bottomMargin: Theme.cardPadding
            visible: !frames.ownCloseColor
            spacing: Theme.s4
            ColorsSwatches {
                objectName: "closeSwatches"
                colors: appearance.swatches
                current: frames.closeColor
                columns: 12
                onPicked: (c) => {
                    myLook.remember("windows")
                    frames.closeColor = c
                }
            }
            Button {
                text: i18nc("@action:button", "View colors")
                onClicked: {
                    closeDialog.selectedColor = frames.closeColor
                    closeDialog.open()
                }
            }
        }
    }

    SectionHeader {
        visible: !Router.onHyprland && frames.rayeFrames
        text: i18nc("@title:group", "Border")
    }

    Expander {
        Layout.fillWidth: true
        visible: !Router.onHyprland && frames.rayeFrames
        expanded: true
        searchId: "window-border"
        iconName: "org.raye.settings-colors"
        iconFallback: "preferences-desktop-color"
        title: i18n("Border around windows")
        description: i18nc("@info", "The line at the edge of every window")

        ExpanderRow {
            searchId: "border-width"
            title: i18n("Border width")
            description: frames.borderWidth === 0 ? i18nc("@info width of the border", "No border") : i18nc("@info", "%1 px", frames.borderWidth)
            Slider {
                objectName: "borderWidthSlider"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                width: Theme.sliderWidth
                from: 0
                to: 6
                stepSize: 1
                snapMode: Slider.SnapAlways
                value: frames.borderWidth
                Accessible.name: i18n("Border width")
                onMoved: {
                    myLook.remember("windows")
                    frames.borderWidth = Math.round(value)
                }
            }
        }
        ExpanderRow {
            searchId: "border-color"
            title: i18n("Border color")
            description: i18nc("@info", "Shown on the window you are using")
            enabled: frames.borderWidth > 0
            ComboBox {
                objectName: "borderColorChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["auto", "accent", "custom"]
                model: [i18nc("@item:inlistbox color of the window border", "Automatic"),
                        i18nc("@item:inlistbox color of the window border", "Accent color"),
                        i18nc("@item:inlistbox color of the window border", "My color")]
                currentIndex: Math.max(0, modes.indexOf(frames.borderColorMode))
                Accessible.name: i18n("Border color") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("windows")
                    frames.borderColorMode = modes[index]
                }
            }
        }
        ColumnLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Theme.cardTextLeft
            Layout.rightMargin: Theme.cardPadding
            Layout.bottomMargin: Theme.cardPadding
            visible: frames.borderColorMode === "custom" && frames.borderWidth > 0
            spacing: Theme.s4
            ColorsSwatches {
                objectName: "borderSwatches"
                colors: appearance.swatches
                current: frames.borderColor
                columns: 12
                onPicked: (c) => {
                    myLook.remember("windows")
                    frames.borderColor = c
                }
            }
            Button {
                text: i18nc("@action:button", "View colors")
                onClicked: {
                    borderDialog.selectedColor = frames.borderColor
                    borderDialog.open()
                }
            }
        }
    }

    LookUndoRow {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s4
        look: myLook
        part: "windows"
    }

    ColorDialog {
        id: closeDialog
        title: i18nc("@title:window", "Choose a color for Close")
        onAccepted: {
            myLook.remember("windows")
            frames.closeColor = selectedColor
        }
    }

    ColorDialog {
        id: borderDialog
        title: i18nc("@title:window", "Choose a border color")
        onAccepted: {
            myLook.remember("windows")
            frames.borderColor = selectedColor
        }
    }
}
