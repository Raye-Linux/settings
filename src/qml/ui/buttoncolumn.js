// SPDX-License-Identifier: GPL-3.0-or-later
.pragma library

// the ButtonColumn of the page an item is on, or null
function of(item) {
    for (let up = item.parent; up; up = up.parent)
        if (up.buttonColumn) // a card on the way may not know its own yet
            return up.buttonColumn
    return null
}
