// SPDX-License-Identifier: GPL-3.0-or-later
// The top of a page that drives KWin (Plasma's window manager): on Hyprland
// nothing would listen, so the page says so instead of looking like it works.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

Rectangle {
    id: note

    property string text: i18nc("@info", "Available on KDE Plasma. Hyprland has its own settings: see Desktop environment.")

    Layout.fillWidth: true
    visible: Router.onHyprland
    implicitHeight: label.implicitHeight + 2 * Theme.s5
    radius: Theme.radiusOverlay
    color: Theme.card
    border.width: 1
    border.color: Theme.cardBorder

    Accessible.role: Accessible.StaticText
    Accessible.name: label.text

    Text {
        id: label
        anchors.fill: parent
        anchors.margins: Theme.s5
        text: note.text
        font: Theme.body
        color: Theme.textSecondary
        wrapMode: Text.WordWrap
        verticalAlignment: Text.AlignVCenter
    }
}
