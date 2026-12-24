// SPDX-License-Identifier: GPL-3.0-or-later
// The icon packs of Personalization > Icons: Raye's own icons, the packs
// added from a file, and "Add a pack".
import QtQuick
import QtQuick.Dialogs
import QtQuick.Layouts
import org.raye.settings

ColumnLayout {
    id: section

    spacing: Theme.s1

    property string message
    property string messageKind: "success"

    IconPacks {
        id: packs
        onAdded: {
            section.messageKind = "success"
            section.message = i18nc("@info", "The icon pack was added. Choose Use to see it.")
        }
        onFailed: (why) => {
            section.messageKind = "error"
            section.message = why === "size" ? i18nc("@info", "This file is too large to be an icon pack.")
                            : why === "taken" ? i18nc("@info", "Icons with this name are already on this PC. Nothing was changed.")
                            : why === "write" ? i18nc("@info", "The icon pack could not be saved. Check that there is free space.")
                            : i18nc("@info", "This file is not an icon pack, or it is damaged. Nothing was changed.")
        }
    }

    InfoBar {
        Layout.fillWidth: true
        open: section.message !== ""
        severity: section.messageKind
        message: section.message
    }
    ButtonCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-themes"
        iconFallback: "document-open"
        title: i18nc("@label", "Add an icon pack from a file")
        description: packs.busy ? i18nc("@info", "Adding the icons…") : i18nc("@info", "A .zip or .tar file with an icon theme for Linux")
        searchId: "icon-pack"
        buttonText: i18nc("@action:button", "Choose a file…")
        enabled: !packs.busy
        onButtonClicked: {
            section.message = ""
            packDialog.open()
        }
    }
    Repeater {
        model: packs.packs
        Card {
            id: pack
            required property var modelData
            Layout.fillWidth: true
            iconName: "org.raye.settings-themes"
            iconFallback: "preferences-desktop-icons"
            iconSource: modelData.picture ?? ""
            title: modelData.id === "" ? i18nc("@label the icons that come with Raye", "Raye's own icons") : modelData.name
            description: modelData.current ? i18nc("@info these icons are the ones shown", "In use") : ""
            Button {
                visible: pack.modelData.id !== ""
                text: i18nc("@action:button", "Remove")
                Accessible.name: i18nc("@action:button", "Remove the icon pack %1", pack.title)
                onClicked: packs.remove(pack.modelData.id)
            }
            Button {
                visible: !pack.modelData.current
                text: i18nc("@action:button use this icon pack", "Use")
                Accessible.name: i18nc("@action:button", "Use %1", pack.title)
                onClicked: packs.use(pack.modelData.id)
            }
        }
    }

    FileDialog {
        id: packDialog
        currentFolder: packs.downloadsFolder()
        title: i18nc("@title:window", "Add an icon pack")
        nameFilters: [i18nc("@item:inlistbox", "Icon packs (%1)", "*.zip *.tar *.tar.gz *.tgz *.tar.xz *.tar.bz2 *.tar.zst")]
        onAccepted: packs.add(selectedFile)
    }
}
