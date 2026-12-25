// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > My look: keep the whole look under a name, use a kept
// one with a click, share it as one file, or go back to Raye's own. Every
// one of these can be undone.
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "My look") }]

    ShellLook { id: shellLook }
    MyLook { id: look }

    property string message
    property string messageKind: "success"
    // the look a dialog is about
    property var subject: ({ id: "", name: "", hasPicture: false })

    function tell(text, kind) {
        // empty first: the bar shows again after it was closed
        message = ""
        messageKind = kind
        message = text
    }
    function importProblem(why) {
        switch (why) {
        case "size": return i18nc("@info", "This file is too large to be a look.")
        case "read": return i18nc("@info", "This file could not be opened.")
        case "write": return i18nc("@info", "The look could not be saved. Check that there is free space.")
        }
        return i18nc("@info", "This file is not a Raye look, or it is damaged. Nothing was changed.")
    }

    InfoBar {
        Layout.fillWidth: true
        open: page.message !== ""
        severity: page.messageKind
        message: page.message
    }

    ButtonCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-my-look"
        iconFallback: "document-save"
        title: i18nc("@label", "Save my look")
        description: i18nc("@info", "Style, colors, shapes, taskbar, Start, windows and background. Pinned apps and files are not part of it.")
        searchId: "save-look"
        buttonText: i18nc("@action:button", "Save…")
        onButtonClicked: {
            nameField.text = ""
            nameDialog.renaming = false
            nameDialog.open()
        }
    }
    ButtonCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-themes"
        iconFallback: "document-open"
        title: i18nc("@label", "Add a look from a file")
        description: i18nc("@info", "A look somebody shared with you. It is added to your looks, not used right away.")
        searchId: "import-look"
        buttonText: i18nc("@action:button", "Choose a file…")
        onButtonClicked: importDialog.open()
    }
    ButtonCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-recovery"
        iconFallback: "edit-undo"
        title: i18nc("@label", "Go back to Raye's own look")
        description: i18nc("@info", "Resets the style, colors, shapes, taskbar, Start and windows. Your background, dark or light mode and pinned apps stay.")
        searchId: "reset-look"
        buttonText: i18nc("@action:button", "Reset")
        onButtonClicked: {
            look.resetAll()
            page.tell(i18nc("@info", "Raye's own look is back. Undo gives you yours again."), "success")
        }
    }
    Button {
        Layout.topMargin: Theme.s3
        objectName: "undoLook"
        text: i18nc("@action:button", "Undo")
        enabled: look.undoable.includes("")
        onClicked: {
            look.undo("")
            page.tell(i18nc("@info", "The look from before is back."), "success")
        }
    }

    SectionHeader { text: i18nc("@title:group", "Your looks") }
    Text {
        Layout.fillWidth: true
        visible: look.looks.length === 0
        text: i18nc("@info", "Looks you save or add show up here.")
        font: Theme.body
        color: Theme.textSecondary
        wrapMode: Text.Wrap
    }
    GridLayout {
        Layout.fillWidth: true
        columns: Math.max(1, Math.floor((page.width - 2 * Theme.contentPadding) / 290))
        columnSpacing: Theme.s4
        rowSpacing: Theme.s4
        Repeater {
            model: look.looks
            Rectangle {
                id: tile
                required property var modelData
                objectName: "lookTile"
                Layout.fillWidth: true
                Layout.maximumWidth: 340
                implicitHeight: tileColumn.implicitHeight + 2 * Theme.s4
                radius: Theme.radiusOverlay
                color: Theme.card
                border.width: 1
                border.color: Theme.cardBorder
                ColumnLayout {
                    id: tileColumn
                    anchors.fill: parent
                    anchors.margins: Theme.s4
                    spacing: Theme.s3
                    PersonalizationPreview {
                        Layout.fillWidth: true
                        Layout.preferredHeight: width * 0.6
                        image: tile.modelData.picture
                        color: tile.modelData.color
                        accent: tile.modelData.accent
                        mode: tile.modelData.mode === "light" ? "day" : "night"
                        readonly property var values: shellLook.values(tile.modelData.style, night)
                        windows10: shellLook.base(tile.modelData.style) === "windows10"
                        glass: tile.modelData.style === "windows7"
                        framed: values.frame !== undefined
                        barTint: values.barTint ?? 0
                        Accessible.ignored: true
                    }
                    Text {
                        Layout.fillWidth: true
                        text: tile.modelData.name
                        // the name can come from somebody else's file
                        textFormat: Text.PlainText
                        font: Theme.bodyStrong
                        color: Theme.text
                        elide: Text.ElideRight
                    }
                    Flow {
                        Layout.fillWidth: true
                        spacing: Theme.s3
                        Button {
                            objectName: "useLook"
                            text: i18nc("@action:button use this look", "Use")
                            Accessible.name: i18nc("@action:button", "Use the look %1", tile.modelData.name)
                            onClicked: {
                                if (look.apply(tile.modelData.id))
                                    page.tell(i18nc("@info", "Your look is now “%1”.", tile.modelData.name), "success")
                            }
                        }
                        Button {
                            text: i18nc("@action:button", "Share…")
                            Accessible.name: i18nc("@action:button", "Share the look %1", tile.modelData.name)
                            onClicked: {
                                page.subject = tile.modelData
                                withPicture.checked = false
                                if (tile.modelData.hasPicture)
                                    shareDialog.open()
                                else
                                    exportDialog.start()
                            }
                        }
                        Button {
                            text: i18nc("@action:button", "Rename…")
                            Accessible.name: i18nc("@action:button", "Rename the look %1", tile.modelData.name)
                            onClicked: {
                                page.subject = tile.modelData
                                nameField.text = tile.modelData.name
                                nameDialog.renaming = true
                                nameDialog.open()
                            }
                        }
                        Button {
                            text: i18nc("@action:button", "Delete…")
                            Accessible.name: i18nc("@action:button", "Delete the look %1", tile.modelData.name)
                            onClicked: {
                                page.subject = tile.modelData
                                deleteDialog.open()
                            }
                        }
                    }
                }
            }
        }
    }

    ContentDialog {
        id: nameDialog
        property bool renaming: false
        title: renaming ? i18nc("@title:window", "Rename this look") : i18nc("@title:window", "Save my look")
        primaryText: renaming ? i18nc("@action:button", "Rename") : i18nc("@action:button", "Save")
        primaryEnabled: nameField.text.trim() !== ""
        onOpened: nameField.forceActiveFocus()
        onAccepted: {
            if (renaming) {
                look.rename(page.subject.id, nameField.text)
            } else if (look.save(nameField.text) === "") {
                page.tell(page.importProblem("write"), "error")
            } else {
                page.tell(i18nc("@info", "Your look is saved."), "success")
            }
        }
        TextField {
            id: nameField
            objectName: "lookName"
            Layout.fillWidth: true
            width: parent ? parent.width : implicitWidth
            maximumLength: 60
            placeholderText: i18nc("@info:placeholder the name of a look", "Name, for example Evening")
            Accessible.name: i18nc("@label:textbox", "Name of the look")
            onAccepted: if (nameDialog.primaryEnabled) nameDialog.accept()
        }
    }
    ContentDialog {
        id: deleteDialog
        title: i18nc("@title:window", "Delete this look?")
        text: i18nc("@info", "“%1” is removed from your looks. What you see now stays as it is.", page.subject.name)
        primaryText: i18nc("@action:button", "Delete")
        onAccepted: look.remove(page.subject.id)
    }
    ContentDialog {
        id: shareDialog
        title: i18nc("@title:window", "Share this look")
        text: i18nc("@info", "The background of this look is a picture of your own. Everybody who gets the file can see it if you put it in.")
        primaryText: i18nc("@action:button", "Continue")
        onAccepted: exportDialog.start()
        Row {
            spacing: Theme.s4
            ToggleSwitch {
                id: withPicture
                objectName: "withPicture"
                text: withPictureLabel.text
            }
            Text {
                id: withPictureLabel
                text: i18nc("@option:check", "Put my background picture in the file")
                font: Theme.body
                color: Theme.text
                Accessible.ignored: true
            }
        }
    }
    FileDialog {
        id: exportDialog
        currentFolder: look.downloadsFolder()
        title: i18nc("@title:window", "Save the look as a file")
        fileMode: FileDialog.SaveFile
        defaultSuffix: "rayelook"
        nameFilters: [i18nc("@item:inlistbox file type", "Raye look (*.rayelook)")]
        function start() {
            selectedFile = Qt.resolvedUrl(currentFolder + "/" + encodeURIComponent(look.fileNameFor(page.subject.name)))
            open()
        }
        onAccepted: {
            if (look.exportTo(page.subject.id, selectedFile, withPicture.checked))
                page.tell(i18nc("@info", "The file is ready to share."), "success")
            else
                page.tell(i18nc("@info", "The file could not be written there."), "error")
        }
    }
    FileDialog {
        id: importDialog
        currentFolder: look.downloadsFolder()
        title: i18nc("@title:window", "Choose a look")
        fileMode: FileDialog.OpenFile
        nameFilters: [i18nc("@item:inlistbox file type", "Raye look (*.rayelook)")]
        onAccepted: {
            if (look.importFrom(selectedFile) !== "")
                page.tell(i18nc("@info", "The look is added to your looks. Choose Use to try it."), "success")
            else
                page.tell(page.importProblem(look.error()), "error")
        }
    }
}
