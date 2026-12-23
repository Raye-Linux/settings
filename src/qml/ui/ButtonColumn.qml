// SPDX-License-Identifier: GPL-3.0-or-later
// The buttons at the right of a page's rows, as one column: each is as wide
// as the longest text needs, and all end at one edge. PageScaffold has one;
// Button and Card find it by themselves, a page does nothing for it.
import QtQuick

QtObject {
    id: column

    property var _joined: []
    property var _members: []

    // by place in the row, counted from the right: a row may hold two buttons
    readonly property var widths: {
        const widest = []
        for (const button of _members)
            if (button && button.visible)
                widest[button.place] = Math.max(widest[button.place] ?? 0, Math.ceil(button.naturalWidth))
        return widest
    }
    // Some buttons stand before a chevron and some do not: the others leave
    // that room too. A closed group counts, or opening it would move the page.
    readonly property real chevronRoom: _mixed ? Theme.actionIconSize + Theme.cardActionGap : 0
    readonly property bool _mixed: _members.some(button => button?.slot?.beforeChevron === true)
                                   && _members.some(button => button?.slot?.beforeChevron === false)

    function join(button) {
        _joined.push(button)
        Qt.callLater(_publish)
    }
    function leave(button) {
        _joined = _joined.filter(other => other !== button)
        Qt.callLater(_publish)
    }
    // many buttons come at once with a list: one round for all of them
    function _publish() { _members = _joined.slice() }
}
