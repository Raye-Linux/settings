// SPDX-License-Identifier: GPL-3.0-or-later
// Gaming > Online games with anti-cheat: what this PC has of what these
// games look for, what is missing, and where to change it. It reads only,
// and says that a full list does not mean a game will run.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Gaming"), target: "gaming" },
             { text: i18nc("@title settings page", "Online games with anti-cheat") }]

    AntiCheatCheck { id: check }

    // read again when the check is: state() is a call, not a property
    function has(line) { return check.done, check.busy, check.state(line) === "ok" }
    readonly property bool secureBoot: has("secure-boot")

    component Line: Card {
        id: row
        property bool ok: false
        // what it is when it is there, what to do when it is not
        property string whenOk
        property string whenMissing
        Layout.fillWidth: true
        description: ok ? whenOk : whenMissing
        Row {
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            spacing: Theme.s2
            StatusGlyph {
                anchors.verticalCenter: parent.verticalCenter
                status: row.ok ? "success" : "caution"
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: row.ok ? i18nc("@info:status this PC has it", "Yes") : i18nc("@info:status this PC does not have it", "Missing")
                font: Theme.body
                color: Theme.text
            }
        }
    }

    InfoBar {
        objectName: "noPromise"
        severity: "warning"
        closable: false
        title: i18nc("@title", "This does not mean Fortnite runs")
        message: i18nc("@info", "This page checks your PC only. Each game's maker decides whether the game starts on Linux, and Raye cannot change that. Fortnite, Valorant and League of Legends do not run on Raye today.")
    }

    Card {
        objectName: "summary"
        Layout.fillWidth: true
        searchId: "anti-cheat"
        iconName: "org.raye.settings-device-security"
        iconFallback: "security-high"
        title: !check.installed ? i18nc("@title", "The check is not installed on this PC")
             : check.busy ? i18nc("@title", "Checking this PC…")
             : !check.done ? i18nc("@title", "The check could not finish")
             : check.ready ? i18nc("@title", "This PC has everything on the list")
             : i18nc("@title", "Something on the list is missing")
        description: check.done && !check.ready
                     ? i18nc("@info", "You only need this for online games with a strict anti-cheat. Everything else works without it.")
                     : check.done ? i18nc("@info", "A game can still refuse to start.")
                     : check.busy ? ""
                     : i18nc("@info", "Nothing on your PC was changed.")
        Button {
            anchors.verticalCenter: parent ? parent.verticalCenter : undefined
            visible: check.installed
            enabled: !check.busy
            text: i18nc("@action:button", "Check again")
            onClicked: check.refresh()
        }
    }

    SectionHeader {
        visible: check.done
        text: i18nc("@title:group", "In your PC's BIOS")
    }
    Line {
        objectName: "secure-boot"
        visible: check.done
        ok: page.secureBoot
        title: i18nc("@label", "Secure Boot")
        whenOk: i18nc("@info", "On.")
        whenMissing: check.legacy
            ? i18nc("@info", "This PC starts in legacy mode, so Secure Boot isn't available.")
            : i18nc("@info", "Off. Do not turn it on in the BIOS first: Raye's key has to be added before. Device security, below, takes you through it.")
    }
    Line {
        objectName: "tpm"
        visible: check.done
        ok: page.has("tpm-2.0") && page.has("measured-boot")
        title: i18nc("@label", "Security chip (TPM 2.0)")
        whenOk: i18nc("@info", "On, and it follows how the PC starts.")
        whenMissing: page.has("tpm-2.0")
            ? i18nc("@info", "The chip is there, but the BIOS does not record how the PC starts. A BIOS update from the maker of your PC can add this.")
            : i18nc("@info", "Not found. In the BIOS, look for TPM, Intel PTT or AMD fTPM and turn it on. Some older PCs do not have one.")
    }
    Line {
        objectName: "iommu"
        visible: check.done
        ok: page.has("iommu-no-passthrough")
        title: i18nc("@label", "Memory protection (IOMMU)")
        whenOk: i18nc("@info", "On.")
        whenMissing: i18nc("@info", "Off. In the BIOS, look for Intel VT-d or AMD IOMMU and turn it on.")
    }

    SectionHeader {
        visible: check.done
        text: i18nc("@title:group", "Done by Raye")
    }
    Line {
        objectName: "kernel"
        visible: check.done
        ok: page.has("signed-kernel") && page.has("bpf-lsm")
        title: i18nc("@label", "Signed system")
        whenOk: i18nc("@info", "The part of Raye that starts first is signed, and the PC checked it.")
        whenMissing: !page.secureBoot
            ? i18nc("@info", "The PC checks this only when Secure Boot is on.")
            : i18nc("@info", "The PC started with a version Raye did not sign. Restart and choose the first line of the start menu.")
    }
    Line {
        objectName: "locked"
        visible: check.done
        ok: page.has("lockdown-integrity") && page.has("lockdown-on-boot-line") && page.has("kexec-disabled")
        title: i18nc("@label", "Locked while running")
        whenOk: i18nc("@info", "Nothing can change the running system from the inside.")
        whenMissing: !page.secureBoot
            ? i18nc("@info", "Raye does this by itself once Secure Boot is on.")
            : i18nc("@info", "Raye does this when the PC starts. Restart it, then check again.")
    }

    SectionHeader { text: i18nc("@title:group", "Related settings") }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-device-security"
        iconFallback: "security-high"
        title: i18nc("@title settings page", "Device security")
        description: i18nc("@info", "Add Raye's key, then turn on Secure Boot, step by step")
        target: "privacy/device-security"
    }
}
