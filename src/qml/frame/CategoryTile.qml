// SPDX-License-Identifier: GPL-3.0-or-later
// A tile of the launch screen grid, from an entry of the layout's tile
// list ({ target, name, summary, icon }).
import QtQuick
import org.raye.settings

Tile {
    id: tile

    property var entry: ({})
    property int tileIndex: 0

    // arrow keys move in the grid; the grid decides where
    signal moveRequested(int index, int dx, int dy)

    target: entry.target || ""
    title: entry.name || ""
    summary: entry.summary || ""
    iconName: entry.icon || ""
    iconFallback: entry.icon || "preferences-system"

    Keys.onLeftPressed: moveRequested(tileIndex, LayoutMirroring.enabled ? 1 : -1, 0)
    Keys.onRightPressed: moveRequested(tileIndex, LayoutMirroring.enabled ? -1 : 1, 0)
    Keys.onUpPressed: moveRequested(tileIndex, 0, -1)
    Keys.onDownPressed: moveRequested(tileIndex, 0, 1)
}
