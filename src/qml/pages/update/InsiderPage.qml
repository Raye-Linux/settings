// SPDX-License-Identifier: GPL-3.0-or-later
// Raye Update › Raye Insider: which updates this PC gets. Stable is the
// default; Public Beta is open to everyone; Beta and Dev are for Raye
// accounts the Raye Team accepted (raye-update docs/insider.md). Leaving is
// going back to Stable: nothing is downgraded.
import QtQuick
import QtQuick.Layouts
import org.raye.settings
import "updatetext.js" as U

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings page", "Raye Update"), target: "update" },
             { text: i18nc("@title settings page", "Raye Insider") }]

    readonly property var status: typeof updates !== "undefined" ? updates : null
    readonly property string channel: status ? status.channel : "stable"
    readonly property var account: accountLoader.status === Loader.Ready && accountLoader.item
                                   ? accountLoader.item.account : null
    readonly property bool signedIn: account !== null && account.signedIn
    // the account module may not say yet: no badges is "not accepted"
    readonly property var badges: account && account.badges !== undefined ? account.badges : []
    property string failure: ""
    property bool leaving: false

    readonly property string website: "https://www.rayelinux.com/insider"

    function choose(name) {
        if (!page.status || name === page.channel)
            return
        page.failure = ""
        page.leaving = name === "stable"
        page.status.setChannel(name)
    }

    function lockText(name) {
        const lock = U.insiderLock(name, page.signedIn, page.badges)
        return lock === "sign-in" ? i18nc("@info", "Sign in to your Raye account in Accounts, then apply on the website.")
             : lock === "apply" ? i18nc("@info", "Apply on the website with your Raye account. You can pick it here once you're accepted.")
             : ""
    }

    Loader {
        id: accountLoader
        active: Router.isAvailable("accounts/raye-account")
        source: Qt.resolvedUrl("../accounts/RayeAccountHandle.qml")
    }

    // A badge the Raye Team just gave unlocks Beta or Dev without a sync:
    // ask the account when the page opens, then every 30 seconds while it
    // stays open (the service sends at most one request every 10 seconds).
    Timer {
        interval: 30000
        repeat: true
        triggeredOnStart: true
        running: page.visible && page.signedIn && page.account !== null
                 && typeof page.account.refreshBadges === "function"
        onTriggered: page.account.refreshBadges()
    }

    Text {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s3
        wrapMode: Text.WordWrap
        font: Theme.body
        color: Theme.textSecondary
        text: i18nc("@info", "Get new Raye features before everyone else and help us make them better. You can go back to Stable at any time.")
    }

    InfoBar {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s3
        open: page.failure !== ""
        severity: "error"
        title: i18nc("@info", "The channel wasn't changed")
        message: page.failure === "cancelled" ? i18nc("@info", "The password wasn't entered. Try again.")
                                              : i18nc("@info", "Raye Update couldn't change the channel. Try again later.")
        onClosed: page.failure = ""
    }

    InfoBar {
        Layout.fillWidth: true
        Layout.bottomMargin: Theme.s3
        open: page.leaving && page.channel === "stable" && !(page.status && page.status.channelBusy)
        severity: "success"
        title: i18nc("@info", "You're back on Stable")
        message: i18nc("@info", "Nothing is taken away: the newer versions you got stay until Stable catches up, then they update from Stable as usual.")
        onClosed: page.leaving = false
    }

    SectionHeader { text: i18nc("@title:group", "Update channel"); first: true }

    RadioCard {
        Layout.fillWidth: true
        searchId: "insider-stable"
        title: i18nc("@title update channel", "Stable")
        description: i18nc("@info", "Tested updates for every day. Recommended.")
        enabled: page.status !== null && !page.status.channelBusy
        checked: page.channel === "stable"
        onClicked: { page.choose("stable"); checked = Qt.binding(() => page.channel === "stable") }
    }
    RadioCard {
        Layout.fillWidth: true
        searchId: "insider-public-beta"
        title: i18nc("@title update channel", "Public Beta")
        description: i18nc("@info", "New features a few weeks early, once they work well. Open to everyone.")
        enabled: page.status !== null && !page.status.channelBusy
        checked: page.channel === "public-beta"
        onClicked: { page.choose("public-beta"); checked = Qt.binding(() => page.channel === "public-beta") }
    }
    RadioCard {
        Layout.fillWidth: true
        searchId: "insider-beta"
        title: i18nc("@title update channel", "Beta")
        description: page.lockText("beta") || i18nc("@info", "Features while we finish them. Expect small problems and tell us about them.")
        enabled: page.status !== null && !page.status.channelBusy
                 && U.insiderAllowed("beta", page.signedIn, page.badges)
        checked: page.channel === "beta"
        onClicked: { page.choose("beta"); checked = Qt.binding(() => page.channel === "beta") }
    }
    RadioCard {
        Layout.fillWidth: true
        searchId: "insider-dev"
        title: i18nc("@title update channel", "Dev")
        description: page.lockText("dev") || i18nc("@info", "Every change as soon as it's made, for people who build Raye. Things can break.")
        enabled: page.status !== null && !page.status.channelBusy
                 && U.insiderAllowed("dev", page.signedIn, page.badges)
        checked: page.channel === "dev"
        onClicked: { page.choose("dev"); checked = Qt.binding(() => page.channel === "dev") }
    }

    Text {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s3
        visible: page.channel === "unknown"
        wrapMode: Text.WordWrap
        font: Theme.body
        color: Theme.textSecondary
        text: i18nc("@info", "This PC gets updates from a channel that isn't one of Raye's. Pick a channel above to go back to Raye's updates.")
    }

    SectionHeader { text: i18nc("@title:group", "Related") }

    NavCard {
        iconName: "org.raye.settings-network"
        iconFallback: "applications-internet"
        title: i18nc("@title", "Join Raye Insider")
        description: i18nc("@info", "Sign up for Public Beta, or apply for Beta and Dev with your Raye account")
        onClicked: Qt.openUrlExternally(page.website)
    }

    Connections {
        target: page.status
        function onChannelFailed(reason) {
            page.leaving = false
            page.failure = reason
        }
    }
}
