// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Icons: other icons from a file (IconsPacks), and a
// picture of your own for an app. The taskbar, Start and every app show it at once.
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import QtQuick.Templates as T
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "Icons") }]

    AppIcons { id: icons }

    property string problem
    // the app the file dialog is about
    property string subject

    function give(icon, file) {
        const why = icons.setPicture(icon, file)
        problem = ""
        if (why === "read")
            problem = i18nc("@info", "This file is not a picture Raye can use. Choose a PNG, JPEG or WebP picture.")
        else if (why !== "")
            problem = i18nc("@info", "The picture could not be saved. Check that there is free space.")
    }

    InfoBar {
        Layout.fillWidth: true
        open: page.problem !== ""
        severity: "error"
        message: page.problem
    }

    SectionHeader { text: i18nc("@title:group", "Icon packs"); first: true }
    IconsPacks { Layout.fillWidth: true }

    SectionHeader { text: i18nc("@title:group", "App icons") }
    ToggleCard {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s3
        objectName: "oneColorIcons"
        title: i18nc("@label", "App icons in one color")
        description: icons.rayeIcons ? i18nc("@info", "Lines in your accent color. Your own pictures and icons that cannot be drawn this way stay as they are")
                                     : i18nc("@info", "This works with Raye's own icons, not with an icon pack")
        searchId: "one-color-icons"
        enabled: icons.rayeIcons || icons.oneColor
        checked: icons.oneColor
        onToggled: icons.oneColor = checked
    }
    Text {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s3
        text: i18nc("@info", "Choose your own picture for an app, or drop a picture on it. It shows on the taskbar, in Start and everywhere else.")
        font: Theme.body
        color: Theme.textSecondary
        wrapMode: Text.Wrap
    }
    ButtonCard {
        Layout.fillWidth: true
        objectName: "resetIcons"
        iconName: "org.raye.settings-recovery"
        iconFallback: "edit-undo"
        title: i18nc("@label", "Give every app its own icon back")
        searchId: "reset-app-pictures"
        buttonText: i18nc("@action:button", "Reset all")
        enabled: icons.changedCount > 0
        onButtonClicked: icons.resetAll()
    }
    TextField {
        Layout.fillWidth: true
        Layout.maximumWidth: 300
        Layout.topMargin: Theme.s3
        Layout.bottomMargin: Theme.s3
        property string searchId: "app-pictures"
        placeholderText: i18nc("@info:placeholder", "Search apps")
        Accessible.name: placeholderText
        onTextChanged: icons.searchText = text
    }

    ListView {
        id: list
        objectName: "appList"
        Layout.fillWidth: true
        Layout.preferredHeight: Math.max(160, Math.min(contentHeight, page.height - 280))
        clip: true
        spacing: Theme.s1
        boundsBehavior: Flickable.StopAtBounds
        // the list is new after each change: stay where the person is
        property real place: 0
        model: icons.apps
        onMovementEnded: place = contentY
        onModelChanged: contentY = Math.max(0, Math.min(place, contentHeight - height))
        T.ScrollBar.vertical: ThinScrollBar {}
        Accessible.role: Accessible.List
        Accessible.name: i18nc("@title:group", "App icons")

        delegate: Item {
            id: row
            required property var modelData
            width: ListView.view.width
            height: card.implicitHeight
            Accessible.role: Accessible.ListItem
            Accessible.name: modelData.name

            Card {
                id: card
                anchors.fill: parent
                title: row.modelData.name
                iconName: row.modelData.icon
                iconFallback: "application-x-executable"
                iconSource: row.modelData.picture
                Button {
                    visible: row.modelData.own
                    text: i18nc("@action:button", "Reset")
                    Accessible.name: i18nc("@action:button", "Give %1 its own icon back", row.modelData.name)
                    onClicked: icons.reset(row.modelData.icon)
                }
                Button {
                    text: i18nc("@action:button", "Choose a picture…")
                    Accessible.name: i18nc("@action:button", "Choose a picture for %1", row.modelData.name)
                    onClicked: {
                        page.subject = row.modelData.icon
                        pictureDialog.open()
                    }
                }
            }
            Rectangle {
                anchors.fill: parent
                visible: drop.containsDrag
                radius: Theme.radiusControl
                color: "transparent"
                border.width: 2
                border.color: Theme.accent
            }
            DropArea {
                id: drop
                anchors.fill: parent
                keys: ["text/uri-list"]
                onDropped: (event) => {
                    if (event.hasUrls) {
                        page.give(row.modelData.icon, event.urls[0])
                        event.acceptProposedAction()
                    }
                }
            }
        }
    }
    Text {
        Layout.fillWidth: true
        visible: list.count === 0
        text: i18nc("@info", "No app has that name.")
        font: Theme.body
        color: Theme.textSecondary
    }

    FileDialog {
        id: pictureDialog
        currentFolder: icons.picturesFolder()
        title: i18nc("@title:window", "Choose a picture")
        nameFilters: [i18nc("@item:inlistbox", "Pictures (%1)", "*.png *.jpg *.jpeg *.webp")]
        onAccepted: page.give(page.subject, selectedFile)
    }
}
