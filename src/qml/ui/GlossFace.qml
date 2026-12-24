// SPDX-License-Identifier: GPL-3.0-or-later
// The glossy key of a look that has one (Theme.face, Theme.menuFace), the
// same drawing as GlossFace of org.raye.ui. Load it only while it is needed.
import QtQuick

Rectangle {
    id: key

    property var face: null
    readonly property var _stops: face ? face.stops : ["transparent", "transparent", "transparent", "transparent"]

    visible: face !== null
    radius: Theme.radiusControl
    border.width: 1
    border.color: face ? face.border : "transparent"
    gradient: Gradient {
        GradientStop { position: 0.00; color: key._stops[0] }
        GradientStop { position: 0.49; color: key._stops[1] }
        GradientStop { position: 0.50; color: key._stops[2] }
        GradientStop { position: 1.00; color: key._stops[3] }
    }
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: Math.max(0, key.radius - 1)
        color: "transparent"
        border.width: 1
        border.color: key.face ? key.face.light : "transparent"
    }
}
