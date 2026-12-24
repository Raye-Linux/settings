// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Windows programs, including programs in shared spaces.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Gaming"), target: "gaming" },
             { text: i18nc("@title settings page", "Windows programs") }]

    readonly property var sys: typeof system !== "undefined" ? system : null
    // every space, the Store's and the double-clicked ones alike, named
    readonly property var programs: sys ? sys.windowsSpaces : []
    // a program the Store put there after this window opened
    Component.onCompleted: if (sys) sys.loadWindowsSpaces()
    property string removing: ""
    property string removingName: ""
    property string removingKey: ""

    Connections {
        target: page.sys
        function onWindowsRemovalFinished(ok) { failure.open = !ok }
    }

    EmptyState {
        objectName: "noPrograms"
        Layout.topMargin: Theme.s7
        visible: page.programs.length === 0
        iconName: "org.raye.settings-windows-programs"
        title: i18nc("@title", "No Windows programs yet")
        message: i18nc("@info", "Double-click a .exe or .msi file to open it. Each program gets its own space, listed here.")
    }

    Text {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s2
        visible: page.programs.length > 0
        wrapMode: Text.WordWrap
        font: Theme.body
        color: Theme.textSecondary
        text: i18nc("@info", "Removing a Windows program deletes it and can delete its settings.")
    }

    Repeater {
        model: page.programs
        delegate: ButtonCard {
            required property var modelData
            Layout.fillWidth: true
            iconName: "org.raye.settings-windows-programs"
            iconFallback: "application-x-ms-dos-executable"
            iconSource: modelData.iconSource
            title: modelData.name
            description: modelData.empty
                ? i18nc("@info a folder left behind by a Windows program that was uninstalled", "No program is installed here. Some files and settings are left.")
                : modelData.size >= 0
                ? i18nc("@info %1 is a size such as 1.2 GB", "Windows program · %1", Qt.locale().formattedDataSize(modelData.size, 1, Locale.DataSizeTraditionalFormat))
                : i18nc("@info", "Windows program")
            enabled: modelData.removable && !page.sys.windowsRemoving
            buttonText: i18nc("@action:button", "Remove")
            onButtonClicked: {
                page.removing = modelData.space
                page.removingName = modelData.name
                page.removingKey = modelData.key
                confirm.open()
            }
        }
    }

    InfoBar {
        id: failure
        Layout.fillWidth: true
        open: false
        severity: "error"
        title: i18nc("@title", "Couldn't remove it")
    }

    SectionHeader { text: i18nc("@title:group", "Related settings") }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-installed-apps"
        iconFallback: "preferences-system"
        title: i18nc("@title settings page", "Installed apps")
        target: "apps/installed"
    }

    ContentDialog {
        id: confirm
        title: i18nc("@title:window %1 is a program", "Remove %1?", page.removingName)
        text: page.removingKey
            ? i18n("This runs the program’s uninstaller. Other programs in the same Windows space will close.")
            : i18n("This deletes the program and its settings. Files you saved in your own folders stay.")
        primaryText: i18nc("@action:button", "Remove")
        onAccepted: {
            failure.open = false
            page.sys.forgetWindowsApp(page.removing, page.removingKey)
        }
    }
}
