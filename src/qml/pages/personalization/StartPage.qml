// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Start: how the menu shares its room between pins and
// recommended items, what it recommends, and the folders next to the power
// button. The menu follows every change at once.
//
// A row for a key the menu does not read yet is not shown: see
// StartSettings.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "Start") }]

    StartSettings { id: start }
    MyLook { id: myLook }

    readonly property bool grid: start.style === "grid" || (start.style === "auto" && look.look === "windows11")

    ShellLook { id: look }

    ComboCard {
        Layout.fillWidth: true
        objectName: "startStyleChoice"
        visible: start.lookAvailable
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18n("Start style")
        description: i18nc("@info", "Automatic follows the desktop style")
        searchId: "start-style"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox style of the Start menu", "Automatic"), value: "auto" },
                { text: i18nc("@item:inlistbox style of the Start menu", "Pins and recommendations"), value: "grid" },
                { text: i18nc("@item:inlistbox style of the Start menu", "App list and tiles"), value: "tiles" },
                { text: i18nc("@item:inlistbox style of the Start menu", "Two columns"), value: "columns" }]
        currentIndex: Math.max(0, indexOfValue(start.style))
        onActivated: (index) => {
            myLook.remember("start")
            start.style = model[index].value
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(start.style)))
        }
    }
    ComboCard {
        Layout.fillWidth: true
        objectName: "startSizeChoice"
        visible: start.lookAvailable
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18n("Start size")
        searchId: "start-size"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox size of the Start menu", "Small"), value: "small" },
                { text: i18nc("@item:inlistbox size of the Start menu", "Normal"), value: "normal" },
                { text: i18nc("@item:inlistbox size of the Start menu", "Large"), value: "large" }]
        currentIndex: Math.max(0, indexOfValue(start.size))
        onActivated: (index) => {
            myLook.remember("start")
            start.size = model[index].value
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(start.size)))
        }
    }
    Expander {
        id: sections
        Layout.fillWidth: true
        visible: start.lookAvailable
        enabled: page.grid
        expanded: true
        searchId: "start-sections"
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18n("Sections of Start")
        description: page.grid ? i18nc("@info", "Turn a section off, or drag it to its new place. With both off, Start opens on all apps.")
                               : i18nc("@info", "For the style with pins and recommendations")

        Repeater {
            model: [{ id: "pinned", text: i18n("Pinned apps") }, { id: "recommended", text: i18n("Recommended apps and files") }]
            delegate: ExpanderRow {
                required property var modelData
                title: modelData.text
                ToggleSwitch {
                    objectName: "section-" + modelData.id
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    text: modelData.text
                    checked: start.sections.includes(modelData.id)
                    onToggled: {
                        myLook.remember("start")
                        start.showSection(modelData.id, checked)
                        checked = Qt.binding(() => start.sections.includes(modelData.id))
                    }
                }
            }
        }
        OrderStrip {
            objectName: "sectionOrder"
            visible: start.sections.length === 2
            Layout.fillWidth: true
            Layout.leftMargin: Theme.cardTextLeft
            Layout.rightMargin: Theme.cardPadding
            Layout.topMargin: Theme.cardPadding
            Layout.bottomMargin: Theme.cardPadding
            label: i18nc("@label", "Order of the sections of Start")
            items: ["pinned", "recommended"]
            names: ({ pinned: i18n("Pinned apps"), recommended: i18n("Recommended apps and files") })
            icons: ({ pinned: "org.raye.settings-apps", recommended: "org.raye.settings-activity-history" })
            order: start.sections.length === 2 ? start.sections : items
            onMoved: order => {
                myLook.remember("start")
                start.sections = order
            }
        }
    }

    SectionHeader {
        property string searchId: "start-layout"
        text: i18nc("@title:group", "Layout")
    }
    RowLayout {
        Layout.fillWidth: true
        spacing: Theme.s2
        RadioCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            title: i18nc("@item Start layout", "More pins")
            description: i18nc("@info Start layout", "Room for more apps")
            checked: start.layout === "pins"
            onClicked: {
                myLook.remember("start")
                start.layout = "pins"
            }
            StartLayoutPreview { pinRows: 4; recommendedRows: 1 }
        }
        RadioCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            title: i18nc("@item Start layout", "Default")
            description: i18nc("@info Start layout", "Pins and recommendations")
            checked: start.layout === "default"
            onClicked: {
                myLook.remember("start")
                start.layout = "default"
            }
            StartLayoutPreview { pinRows: 3; recommendedRows: 2 }
        }
        RadioCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            title: i18nc("@item Start layout", "More recommendations")
            description: i18nc("@info Start layout", "Room for more recent items")
            checked: start.layout === "recommendations"
            onClicked: {
                myLook.remember("start")
                start.layout = "recommendations"
            }
            StartLayoutPreview { pinRows: 2; recommendedRows: 3 }
        }
    }

    SectionHeader {
        property string searchId: "start-icon-size"
        visible: start.iconSizeFollowed
        text: i18nc("@title:group", "Start icon size")
    }
    RowLayout {
        visible: start.iconSizeFollowed
        Layout.fillWidth: true
        spacing: Theme.s2
        RadioCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            title: i18nc("@item Start icon size", "Normal")
            checked: start.iconSize === "normal"
            onClicked: {
                myLook.remember("start")
                start.iconSize = "normal"
            }
        }
        RadioCard {
            Layout.fillWidth: true
            Layout.preferredWidth: 1
            title: i18nc("@item Start icon size", "Large")
            checked: start.iconSize === "large"
            onClicked: {
                myLook.remember("start")
                start.iconSize = "large"
            }
        }
    }

    SectionHeader { text: i18nc("@title:group", "What Start shows") }
    ToggleCard {
        Layout.fillWidth: true
        searchId: "start-recommended"
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18nc("@title", "Show new apps and recent files in Start")
        description: i18nc("@info", "The Recommended part of the menu")
        checked: start.recommended
        onCheckedChanged: if (checked !== start.recommended) {
            myLook.remember("start")
            start.recommended = checked
        }
    }
    ToggleCard {
        Layout.fillWidth: true
        visible: start.recentAppsFollowed
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18nc("@title", "Show recently added apps")
        checked: start.recentApps
        onCheckedChanged: if (checked !== start.recentApps) {
            myLook.remember("start")
            start.recentApps = checked
        }
    }
    ToggleCard {
        Layout.fillWidth: true
        visible: start.mostUsedFollowed
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18nc("@title", "Show most used apps")
        checked: start.mostUsed
        onCheckedChanged: if (checked !== start.mostUsed) {
            myLook.remember("start")
            start.mostUsed = checked
        }
    }
    ToggleCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18nc("@title", "Add new apps to the desktop")
        description: i18nc("@info", "Apps you install get a shortcut on the desktop, and it goes when the app is removed")
        checked: start.addNewApps
        onCheckedChanged: if (checked !== start.addNewApps) start.addNewApps = checked
    }
    NavCard {
        Layout.fillWidth: true
        searchId: "start-folders"
        iconName: "org.raye.settings-start-folders"
        iconFallback: "folder"
        title: i18nc("@title settings page", "Folders")
        description: i18nc("@info", "Choose which folders appear next to the power button")
        target: "personalization/start-folders"
    }

    LookUndoRow {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s4
        look: myLook
        part: "start"
    }
}
