// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Shapes: four sliders over a live preview, for how
// round, how see-through and how roomy Raye is, and how fast it moves.
// What is chosen here goes over every style. Undo takes one change back,
// Reset gives the shapes of the style again.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "Shapes") }]

    ShapesSettings { id: shapeSettings }
    MyLook { id: look }
    AppearanceSettings { id: appearance }
    BackgroundSettings { id: background; night: Theme.night }

    // from slow to off; Plasma's factor is a length, so slow is large
    readonly property var speeds: [
        { factor: 2, name: i18nc("@item animation speed", "Very slow") },
        { factor: 1.5, name: i18nc("@item animation speed", "Slow") },
        { factor: 1, name: i18nc("@item animation speed", "Normal") },
        { factor: 0.6, name: i18nc("@item animation speed", "Fast") },
        { factor: 0.3, name: i18nc("@item animation speed", "Very fast") },
        { factor: 0, name: i18nc("@item animation speed", "Off") }
    ]
    readonly property var densities: [
        { id: "compact", name: i18nc("@item density of rows and buttons", "Compact") },
        { id: "normal", name: i18nc("@item density of rows and buttons", "Normal") },
        { id: "roomy", name: i18nc("@item density of rows and buttons", "Roomy") }
    ]

    function nearestSpeed(factor) {
        let best = 0
        for (let i = 1; i < speeds.length; ++i) {
            if (Math.abs(speeds[i].factor - factor) < Math.abs(speeds[best].factor - factor))
                best = i
        }
        return best
    }

    ShapesPreview {
        Layout.fillWidth: true
        Layout.maximumWidth: 720
        Layout.bottomMargin: Theme.s5
        shapes: shapeSettings
        transparent: appearance.transparency
        image: background.mode === "picture" ? (background.previewImage.toString() !== "" ? background.previewImage
               : background.wallpapers.length > 0 ? background.wallpapers[0].preview : "") : ""
        color: background.mode === "color" ? background.color : Theme.backdropSolid
    }

    SliderCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-shapes"
        iconFallback: "window"
        title: i18nc("@label:slider", "Corners")
        description: i18nc("@info", "How round windows, menus and buttons are")
        searchId: "corners"
        from: 0
        to: 200
        stepSize: 25
        value: shapeSettings.corners
        textFromValue: (v) => v === 0 ? i18nc("@item corners", "Square") : v < 100 ? i18nc("@item corners", "Slightly round")
                            : v === 100 ? i18nc("@item corners", "Round") : i18nc("@item corners", "Very round")
        onMoved: {
            look.remember("shapes")
            shapeSettings.corners = value
        }
    }
    SliderCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-transparency"
        iconFallback: "preferences-desktop-effects"
        title: i18nc("@label:slider", "Transparency")
        description: appearance.transparency ? i18nc("@info", "How much shows through menus, panels and the taskbar")
                                             : i18nc("@info", "Turn on Transparency effects in Colors to use this")
        enabled: appearance.transparency
        searchId: "transparency-level"
        from: 0
        to: 70
        stepSize: 5
        value: 100 - shapeSettings.opacity
        textFromValue: (v) => i18nc("@item a level in percent", "%1%", Math.round(v))
        onMoved: {
            look.remember("shapes")
            shapeSettings.opacity = 100 - value
        }
    }
    SliderCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-text-size"
        iconFallback: "zoom-fit-height"
        title: i18nc("@label:slider", "Density")
        description: i18nc("@info", "The height of rows, menus and buttons. Some open apps follow after they are opened again.")
        searchId: "density"
        from: 0
        to: 2
        stepSize: 1
        value: Math.max(0, page.densities.findIndex((d) => d.id === shapeSettings.density))
        textFromValue: (v) => page.densities[Math.round(v)].name
        onMoved: {
            look.remember("shapes")
            shapeSettings.density = page.densities[Math.round(value)].id
        }
    }
    SliderCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-visual-effects"
        iconFallback: "speedometer"
        title: i18nc("@label:slider", "Animation speed")
        description: i18nc("@info", "How fast windows and menus open and move")
        searchId: "animation-speed"
        from: 0
        to: page.speeds.length - 1
        stepSize: 1
        value: page.nearestSpeed(shapeSettings.animationFactor)
        textFromValue: (v) => page.speeds[Math.round(v)].name
        onMoved: {
            look.remember("shapes")
            shapeSettings.animationFactor = page.speeds[Math.round(value)].factor
        }
    }

    LookUndoRow {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s4
        look: look
        part: "shapes"
    }

    SectionHeader { text: i18nc("@title:group", "Related settings") }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-colors"
        iconFallback: "preferences-desktop-color"
        title: i18nc("@title settings page", "Colors")
        description: i18nc("@info", "Accent color, transparency effects, dark or light")
        target: "personalization/colors"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-my-look"
        iconFallback: "preferences-desktop-theme"
        title: i18nc("@title settings page", "My look")
        description: i18nc("@info", "Save, share or reset the whole look")
        target: "personalization/my-look"
    }
}
