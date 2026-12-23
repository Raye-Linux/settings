// SPDX-License-Identifier: GPL-3.0-or-later
// Undo and Reset at the end of a page of the look. The page calls
// look.remember(part) before each change.
//
//   MyLook { id: look }
//   LookUndoRow { look: look; part: "taskbar" }
import QtQuick
import org.raye.settings

Row {
    id: row

    required property var look
    // a part of LookStore's table: "shapes", "taskbar", "start", "windows"...
    required property string part

    spacing: Theme.s3

    Button {
        objectName: "undo"
        text: i18nc("@action:button", "Undo")
        enabled: row.look.undoable.includes(row.part)
        onClicked: row.look.undo(row.part)
    }
    Button {
        objectName: "reset"
        text: i18nc("@action:button", "Reset this page")
        enabled: row.look.customized.includes(row.part)
        onClicked: row.look.reset(row.part)
    }
}
