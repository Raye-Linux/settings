// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons > Icon style. The choices are put on together with
// the button: drawing every icon again takes a few seconds.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

ColumnLayout {
    id: style

    required property AppIcons icons

    // what is chosen here and not yet put on
    property string colors
    property string outline
    property string outlineColor

    readonly property bool different: colors !== icons.colors || outline !== icons.outline
                                      || (outline !== "off" && outlineColor !== icons.outlineColor)

    // an accent of the background must not undo a choice being made
    property string used
    readonly property string inUse: [icons.colors, icons.outline, icons.outlineColor].join(" ")

    function reload() {
        used = inUse
        colors = icons.colors
        outline = icons.outline
        outlineColor = icons.outlineColor
    }
    function chooseColors(value) {
        // one color is made of lines: it comes with one, in the accent color
        if (value === "one" && colors !== "one" && outline === "off") {
            outline = "thin"
            outlineColor = "accent"
        }
        colors = value
    }

    spacing: Theme.s1
    Component.onCompleted: reload()
    Connections {
        target: style.icons
        function onStyleChanged() { if (style.inUse !== style.used) style.reload() }
    }

    ComboCard {
        Layout.fillWidth: true
        objectName: "iconColors"
        title: i18nc("@label:listbox of the icons", "Colors")
        description: !style.icons.rayeIcons ? i18nc("@info", "This works with Raye's own icons, not with an icon pack")
                   : style.colors === "dark" ? i18nc("@info", "Deeper colors, the signs stay light")
                   : style.colors === "one" ? i18nc("@info", "Lines in one color. Icons that cannot be drawn this way stay as they are")
                   : i18nc("@info", "Every icon in its own colors")
        searchId: "icon-colors"
        enabled: style.icons.rayeIcons
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox icon colors", "Normal"), value: "normal" },
                { text: i18nc("@item:inlistbox icon colors", "Dark"), value: "dark" },
                { text: i18nc("@item:inlistbox icon colors", "One color"), value: "one" }]
        currentIndex: Math.max(0, indexOfValue(style.colors))
        onActivated: {
            style.chooseColors(currentValue)
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(style.colors)))
        }
    }
    ComboCard {
        id: outlineCard
        Layout.fillWidth: true
        objectName: "iconOutline"
        title: i18nc("@label:listbox of the icons", "Outline")
        description: i18nc("@info", "A line around each icon")
        searchId: "icon-outline"
        enabled: style.icons.rayeIcons
        textRole: "text"
        valueRole: "value"
        readonly property var widths: [{ text: i18nc("@item:inlistbox outline of the icons", "Thin"), value: "thin" },
                                       { text: i18nc("@item:inlistbox outline of the icons", "Thick"), value: "thick" }]
        model: style.colors === "one" ? widths : [{ text: i18nc("@item:inlistbox outline of the icons", "Off"), value: "off" }, ...widths]
        currentIndex: Math.max(0, indexOfValue(style.outline))
        onActivated: {
            style.outline = currentValue
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(style.outline)))
        }
    }
    ComboCard {
        Layout.fillWidth: true
        objectName: "iconOutlineColor"
        title: i18nc("@label:listbox of the icons", "Outline color")
        description: style.outlineColor === "auto" ? i18nc("@info", "White in dark mode, black in light mode") : ""
        searchId: "icon-outline-color"
        enabled: style.icons.rayeIcons && style.outline !== "off"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox outline color", "Automatic"), value: "auto" },
                { text: i18nc("@item:inlistbox outline color", "Accent color"), value: "accent" },
                { text: i18nc("@item:inlistbox outline color", "White"), value: "white" },
                { text: i18nc("@item:inlistbox outline color", "Black"), value: "black" }]
        currentIndex: Math.max(0, indexOfValue(style.outlineColor))
        onActivated: {
            style.outlineColor = currentValue
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(style.outlineColor)))
        }
    }
    Card {
        Layout.fillWidth: true
        title: style.different ? i18nc("@label", "Your choices are not used yet") : i18nc("@label", "Use these icons")
        description: i18nc("@info", "Your own pictures and icon packs stay as they are. New icons take a few seconds")
        searchId: "icon-style-reset"
        Button {
            objectName: "iconStyleReset"
            text: i18nc("@action:button icon style", "Back to normal")
            enabled: style.icons.styled || style.different
            onClicked: {
                style.icons.setStyle("normal", "off", "auto")
                style.reload()
            }
        }
        Button {
            objectName: "iconStyleApply"
            accent: true
            text: i18nc("@action:button icon style", "Use this style")
            enabled: style.icons.rayeIcons && style.different
            onClicked: style.icons.setStyle(style.colors, style.outline, style.outlineColor)
        }
    }
}
