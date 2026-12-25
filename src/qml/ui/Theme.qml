// SPDX-License-Identifier: GPL-3.0-or-later
// The look of Raye Settings in one place: colours, type, sizes and
// motion. Every component under ui/ and every page reads from here and
// never writes a colour of its own.
//
// Colours are the Raye tokens (theme/tokens/raye-tokens.json, the same
// values as org.raye.ui Tokens): Night or Day follows the colour scheme
// in use (Raye Night, Raye Day, Plasma's day/night switch) and the
// accent follows the user's accent colour. Values with alpha are drawn
// over the window backdrop; the *Solid ones are what they look like on
// an opaque window. Sizes are logical pixels, the metrics of a Windows
// Settings row with Raye's few changes (radius 6, rows of 64 without a
// description). Durations are the Fluent ones, scaled by the user's
// animation speed and 0 when animations are off.
pragma Singleton

import QtQuick
import org.kde.kirigami as Kirigami
import org.raye.settings

QtObject {
    id: theme

    // The colour scheme of the application window. Kirigami.Theme sits on
    // this object itself: read through a child item it answers black.
    Kirigami.Theme.colorSet: Kirigami.Theme.Window
    Kirigami.Theme.inherit: false

    readonly property var _scheme: readScheme(Kirigami.Theme.backgroundColor,
                                              Kirigami.Theme.textColor,
                                              Kirigami.Theme.highlightColor)
    // "night" or "day" pins the mode (the gallery, a preview card),
    // "" follows the colour scheme
    property string forceMode: ""
    readonly property bool night: forceMode === "night" ? true
                                : forceMode === "day" ? false : _scheme.night
    readonly property bool day: !night
    // A colour picked by hand for a preview; "" follows the scheme.
    property color forceAccent: "transparent"

    // --- accent -------------------------------------------------------
    // a look may bring its own accent; one the person chose stays
    readonly property color accent: forceAccent.a > 0 ? forceAccent
                                  : _over.accent && !_shellLook.accentChosen && Qt.colorEqual(_scheme.accent, "#7b3cff") ? _over.accent
                                  : _scheme.accent
    readonly property bool defaultAccent: Qt.colorEqual(accent, "#7b3cff")
    readonly property var _accent: defaultAccent ? (night ? _nightAccent : _dayAccent)
                                                 : deriveAccent(accent, night)
    readonly property var _nightAccent: ({ hover: "#8950ff", pressed: "#6a2fe6", text: "#b48cff", disabled: "#3a2a5e", onAccent: "#ffffff" })
    readonly property var _dayAccent: ({ hover: "#6c2ff0", pressed: "#5f27d6", text: "#6a2fe6", disabled: "#c9b8f2", onAccent: "#ffffff" })
    readonly property color accentHover: _accent.hover
    readonly property color accentPressed: _accent.pressed
    // links and accent text on the page
    readonly property color accentText: _accent.text
    readonly property color accentDisabled: _accent.disabled
    readonly property color textOnAccent: _accent.onAccent
    // The far end of the accent gradient (nav pill, toggles, focus glow):
    // the accent itself, so those read as one flat colour
    readonly property color accentGlowEnd: accent
    // no light around focused and primary things: their own lines show them
    readonly property color glow: "transparent"

    // --- surfaces ------------------------------------------------------
    // The window: bg.base, see-through over the blurred wallpaper when
    // the window gets blur (90 % Night, 88 % Day), opaque otherwise.
    readonly property color backdrop: _shapes.ownOpacity ? Qt.alpha(backdropSolid, 0.5 + _shapes.opacity / 200) : Qt.alpha(backdropSolid, night ? 0.90 : 0.88)
    readonly property color backdropSolid: _over.bgBase ?? (night ? "#141318" : "#f5f4f7")
    // nav pane and side areas
    readonly property color paneSolid: _over.bgSecondary ?? (night ? "#100f13" : "#eeedf1")
    // the content area beside the nav pane (bg.layer)
    readonly property color layer: _over.bgLayer ?? (night ? "#08ffffff" : "#99ffffff")
    readonly property color layerSolid: _over.bgLayerSolid ?? (night ? "#1b1a1f" : "#fbfbfc")
    // settings cards (bg.card, bg.card.hover; pressed one step back)
    readonly property color card: _over.bgCard ?? (night ? "#0dffffff" : "#d9ffffff")
    readonly property color cardSolid: _over.bgCardSolid ?? (night ? "#212026" : "#ffffff")
    readonly property color cardHover: night ? "#14ffffff" : "#f7f7f9"
    readonly property color cardPressed: night ? "#09ffffff" : "#f2f1f4"
    readonly property color cardBorder: _over.strokeCard ?? (night ? "#33000000" : "#1217151c")
    // the 1 px lit top edge of a card, Night only (Day has its shadow)
    readonly property color cardTopEdge: night ? "#0fffffff" : "transparent"
    // popups, combo lists, dialogs: the highest solid layer
    readonly property color flyout: _over.menuFill ?? (night ? "#211f26" : "#ffffff")
    readonly property color flyoutFooter: night ? "#1a191f" : "#f5f4f7"
    // behind a dialog
    readonly property color smoke: night ? "#66000000" : "#4c17151c"

    // --- controls ------------------------------------------------------
    readonly property color control: night ? "#12ffffff" : "#d9ffffff"
    readonly property color controlHover: night ? "#1affffff" : "#f7f7f9"
    readonly property color controlPressed: night ? "#0affffff" : "#f2f1f4"
    // plain buttons, where a look fills them more than its fields
    readonly property color button: _over.fillButton ?? control
    readonly property color buttonHover: _over.fillButtonHover ?? controlHover
    readonly property color buttonPressed: _over.fillButtonPressed ?? controlPressed
    readonly property color controlDisabled: night ? "#1c1b20" : "#f2f1f4"
    readonly property color inputActive: night ? "#100f13" : "#ffffff"
    readonly property color subtleHover: _over.fillSubtleHover ?? (night ? "#0fffffff" : "#0a17151c")
    readonly property color subtlePressed: _over.fillSubtlePressed ?? (night ? "#0affffff" : "#0617151c")
    readonly property color subtleSelected: _over.fillSubtleSelected ?? (night ? "#17ffffff" : "#0f17151c")
    readonly property color strokeControl: _over.strokeControl ?? (night ? "#12ffffff" : "#1417151c")
    readonly property color strokeControlBottom: _over.strokeControlBottom ?? (night ? "#0affffff" : "#2917151c")
    // checkbox, radio, toggle and slider rails at rest: 3:1 on any layer
    readonly property color strokeStrong: night ? "#8b8893" : "#85828d"
    readonly property color strokeSurface: night ? "#17ffffff" : "#1a17151c"
    readonly property color flyoutBorder: _over.menuBorder ?? strokeSurface
    readonly property color divider: _over.strokeDivider ?? (night ? "#14ffffff" : "#1417151c")

    // --- text ----------------------------------------------------------
    readonly property color text: night ? "#f1f0f4" : "#17151c"
    readonly property color textSecondary: night ? "#b5b3bc" : "#54525b"
    readonly property color textTertiary: night ? "#97949f" : "#6c6975"
    readonly property color textDisabled: night ? "#7a7883" : "#8b8993"

    // --- focus (keyboard only) -----------------------------------------
    readonly property color focusOuter: night ? "#f1f0f4" : "#17151c"
    readonly property color focusInner: night ? "#b2000000" : "#b2ffffff"

    // --- status ----------------------------------------------------------
    readonly property color critical: night ? "#ff6b85" : "#c4264b"
    readonly property color caution: night ? "#ffc857" : "#9a6200"
    readonly property color success: night ? "#5fe0a1" : "#0e7c48"
    readonly property color info: night ? "#8fb8ff" : "#2f5fc9"
    readonly property color shadow: night ? "#000000" : "#17151c"

    // --- brand, the same in both modes ----------------------------------
    readonly property color brandViolet: "#7b3cff"
    readonly property color brandMagenta: "#c040ff"

    // --- type (Inter; Raye's body is 10 pt, Segoe's 14 px optically) ----
    readonly property font caption: Qt.font({ family: "Inter", pointSize: 9, weight: Font.Normal })
    readonly property font captionStrong: Qt.font({ family: "Inter", pointSize: 9, weight: Font.DemiBold })
    readonly property font body: Qt.font({ family: "Inter", pointSize: 10, weight: Font.Normal })
    readonly property font bodyStrong: Qt.font({ family: "Inter", pointSize: 10, weight: Font.DemiBold })
    readonly property font bodyLarge: Qt.font({ family: "Inter", pointSize: 12.75, weight: Font.Normal })
    readonly property font tileTitle: Qt.font({ family: "Inter", pointSize: 11.25, weight: Font.DemiBold })
    readonly property font subtitle: Qt.font({ family: "Inter", pointSize: 14.25, weight: Font.DemiBold })
    readonly property font title: Qt.font({ family: "Inter Display", pointSize: 20.25, weight: Font.DemiBold })
    readonly property font titleLarge: Qt.font({ family: "Inter Display", pointSize: 28.5, weight: Font.DemiBold })
    readonly property int captionLineHeight: 16
    readonly property int bodyLineHeight: 20
    readonly property int subtitleLineHeight: 26
    readonly property int titleLineHeight: 34

    // --- geometry ------------------------------------------------------
    readonly property int s1: 2
    readonly property int s2: 4
    readonly property int s3: 8
    readonly property int s4: 12
    readonly property int s5: 16
    readonly property int s6: 20
    readonly property int s7: 24
    readonly property int s8: 32

    // --- the look: rayeshellrc [Appearance] Look ------------------------
    // "windows11" (the default), "windows10", "windows7" or "retro", the switch the taskbar,
    // Start and every Raye app follow (raye-tokens.json "looks", the same
    // as org.raye.ui Tokens): Windows 10 squares every corner, lays the
    // launch screen out as flat tiles and marks the chosen row of the
    // pane with a full-height bar. forceLook pins it (gallery, tests).
    property string forceLook: ""
    readonly property ShellLook _shellLook: ShellLook {}
    readonly property string look: ["retro", "windows7", "windows10", "windows11"].includes(forceLook) || forceLook === _shellLook.look ? forceLook
                                 : forceLook !== "" ? "windows11" : _shellLook.look
    // what the look's own file changes (looks/README.md in the theme),
    // the values every Raye app reads; nothing for the default look
    readonly property var _over: look !== "windows11" ? _shellLook.values(look, night) : ({})
    // glossy keys: { stops, border, light, text }, or null for flat ones
    readonly property bool glossy: _over.faceRest !== undefined
    function face(primary, enabled, hovered, pressed) {
        return !glossy ? null : !enabled ? _over.faceDisabled : pressed ? _over.facePressed
             : hovered ? _over.faceHover : primary ? _over.faceDefault : _over.faceRest
    }
    // the chosen row of a menu, and the column of its icons (0 for none)
    readonly property var menuFace: _over.menuFace ?? null
    readonly property int menuGutter: _over.menuGutter ?? 0
    readonly property color menuGutterLine: _over.menuGutterLine ?? "transparent"
    readonly property int menuItemPadding: _over.menuItemPadding ?? 12
    readonly property bool windows10: _shellLook.base(look) === "windows10"
    // headings: the title of a page and the name over a group of rows
    readonly property color headingColor: _over.headingColor ?? text
    readonly property font heading: Qt.font({ family: "Inter Display", pointSize: _over.headingSize ?? 20.25, weight: _over.headingWeight ?? Font.DemiBold })
    readonly property color sectionColor: _over.sectionColor ?? text
    readonly property font section: Qt.font({ family: "Inter", pointSize: _over.sectionSize ?? 10, weight: _over.sectionWeight ?? Font.DemiBold })
    // rows: "card" (each on its own card), "flat" (nothing at rest) or
    // "line" (one list, a thin line between two rows)
    readonly property string rowStyle: _over.rowStyle ?? (windows10 ? "flat" : "card")
    // the chosen row of the list at the left: "pill", "bar" or "plain"
    // (no mark, filled like the chosen row of a menu)
    readonly property string navStyle: _over.navStyle ?? (windows10 ? "bar" : "pill")

    // the person's own shapes (Personalization > Shapes) go over the look
    readonly property ShapesSettings _shapes: ShapesSettings {}
    function rounded(standard, look) {
        return _shapes.ownCorners ? Math.round(standard * _shapes.corners / 100) : look
    }
    function sized(usual, compact, roomy) {
        return _shapes.density === "compact" ? compact : _shapes.density === "roomy" ? roomy : usual
    }

    readonly property real radiusControl: rounded(6, _over.radiusControl ?? (windows10 ? 0 : 6))   // buttons, fields, info bars
    readonly property real radiusCard: rounded(6, _over.radiusCard ?? radiusControl)
    readonly property real radiusOverlay: rounded(8, _over.radiusOverlay ?? (windows10 ? 0 : 8))   // popups, dialogs, tiles
    readonly property real menuRadius: rounded(8, _over.menuRadius ?? radiusOverlay)
    readonly property real menuItemRadius: rounded(4, _over.menuItemRadius ?? 4)
    readonly property real radiusCheck: Math.min(4, radiusControl)   // check boxes, small buttons in a field
    readonly property real radiusTooltip: rounded(4, _over.radiusTooltip ?? (windows10 ? 0 : 4))
    readonly property real radiusSmall: rounded(2, windows10 ? 0 : 2)     // progress, slider rails

    readonly property int controlHeight: sized(32, 28, 36)
    readonly property int controlMinWidth: 120     // the right side of a card
    readonly property int iconSize: 20             // card and nav icons
    readonly property int actionIconSize: 13       // chevron, open-elsewhere
    readonly property int cardPadding: 16
    readonly property int cardMinHeight: sized(68, 56, 80)        // a row with a description
    readonly property int cardMinHeightCompact: sized(64, 50, 74) // a row without one
    readonly property int cardIconLeft: 18         // padding 16 + 2
    readonly property int cardTextLeft: 58         // where every row's text starts
    readonly property int cardHeaderGap: 24        // header block to its control
    readonly property int cardActionGap: 14        // control to chevron
    readonly property int cardWrapWidth: 476       // below this the control goes under
    readonly property int cardWrapWidthNoIcon: 286
    readonly property int cardTextMin: 120         // the same when less is left for the text
    // controls: a switch is a "pill", an "outline" (a pill of lines) or a
    // "check" (a box with a check mark); a slider has a "round" handle, a
    // "bar" or a "key" (the glossy key); progress is a "line" or a "block"
    readonly property string switchStyle: _over.switchStyle ?? "pill"
    readonly property string sliderStyle: _over.sliderStyle ?? "round"
    readonly property string progressStyle: _over.progressStyle ?? "line"
    // a round choice: "filled" with the accent, or a "ring" with a dot
    readonly property string radioStyle: _over.radioStyle ?? "filled"
    // the line around a field (accent when it has the keyboard) and around
    // a plain button under the pointer; 0 for Raye's own edges
    readonly property int fieldFrame: _over.fieldFrame ?? 0
    readonly property int buttonFrame: _over.buttonFrame ?? 0
    // scroll bars: a thin "line" that hides, or a "bar" that stays
    readonly property string scrollStyle: _over.scrollStyle ?? "line"
    // the tiles of the first page rise under the pointer
    readonly property bool tilesRise: _over.tilesRise ?? !windows10
    readonly property int cardSpacing: rowStyle === "line" ? 0 : 4
    readonly property int expanderRowHeight: sized(52, 44, 60)
    readonly property int sectionHeaderTop: 28
    readonly property int sectionHeaderBottom: 8
    readonly property int toggleWidth: 40
    readonly property int toggleHeight: 20
    readonly property int toggleKnob: 12
    readonly property int toggleKnobHover: 14
    readonly property int sliderWidth: 240
    readonly property int sliderTrack: 4
    readonly property int sliderThumb: 20
    readonly property int progressHeight: _over.progressHeight ?? 3
    readonly property int pillWidth: 3
    readonly property int pillHeight: 18
    readonly property int contentMaxWidth: 1000
    readonly property int contentPadding: 32
    readonly property int tileMinWidth: 260
    readonly property int tileMinHeight: 96
    readonly property int tileIconSize: 40
    readonly property int dialogMinWidth: 320
    readonly property int dialogMaxWidth: 548
    readonly property int popupItemHeight: sized(_over.sizeMenuItem ?? 32, 26, 38)
    readonly property int focusRingOffset: 3       // outer 2 + inner 1, outside the control

    // --- motion ------------------------------------------------------
    // Plasma's animation speed (kdeglobals AnimationDurationFactor) as
    // Kirigami reads it: 200 ms at speed 1. Writable for the tests.
    property real motionFactor: Kirigami.Units.longDuration / 200
    // "no animations" leaves Kirigami 1 ms: that is off
    readonly property bool animationsOff: motionFactor * 200 <= 1
    readonly property int durationFaster: animationsOff ? 0 : Math.round(83 * motionFactor)
    readonly property int durationFast: animationsOff ? 0 : Math.round(167 * motionFactor)
    readonly property int durationNormal: animationsOff ? 0 : Math.round(250 * motionFactor)
    readonly property int durationSlow: animationsOff ? 0 : Math.round(333 * motionFactor)
    readonly property int durationFlash: animationsOff ? 0 : Math.round(1200 * motionFactor)
    // enter: decelerate, like cubic-bezier(0, 0, 0, 1); exit: accelerate
    readonly property int easingEnter: Easing.OutQuint
    readonly property int easingFast: Easing.OutCubic
    readonly property int easingExit: Easing.InCubic

    // --- helpers ------------------------------------------------------

    // Night or Day and the accent, from a window background, its text
    // and the highlight. Before the platform theme is loaded every role
    // is black; Qt's own palette and Plasma's built-in one are what a
    // program gets with no colour scheme at all. Raye never ships those,
    // so all three paint Raye Night with the Raye accent.
    function readScheme(background, text, highlight) {
        if (contrast(background, text) <= 1.5 || isFallbackPalette(background, highlight))
            return { night: true, accent: Qt.color("#7b3cff") }
        return { night: luminance(background) < 0.5, accent: Qt.color(highlight) }
    }

    function isFallbackPalette(background, highlight) {
        const windows = ["#efefef", "#eff0f1"]
        const highlights = ["#308cc6", "#3daee9"]
        return windows.some(c => Qt.colorEqual(background, c))
            && highlights.some(c => Qt.colorEqual(highlight, c))
    }

    // WCAG 2 relative luminance
    function luminance(c) {
        c = Qt.color(c)
        function lin(v) { return v <= 0.04045 ? v / 12.92 : Math.pow((v + 0.055) / 1.055, 2.4) }
        return 0.2126 * lin(c.r) + 0.7152 * lin(c.g) + 0.0722 * lin(c.b)
    }

    function contrast(a, b) {
        const la = luminance(a), lb = luminance(b)
        return (Math.max(la, lb) + 0.05) / (Math.min(la, lb) + 0.05)
    }

    // a moved toward b by t (0..1), opaque, kept on 8 bits
    function mix(a, b, t) {
        a = Qt.color(a); b = Qt.color(b)
        function ch(x, y) { return Math.round((x + (y - x) * t) * 255) / 255 }
        return Qt.rgba(ch(a.r, b.r), ch(a.g, b.g), ch(a.b, b.b), 1)
    }

    // The shades of any accent: hover and pressed a step lighter or
    // darker, text on it white or Raye ink (whichever reads), and an
    // accent text colour lightened (Night) or darkened (Day) until it
    // reads on the window. The Qt style derives them the same way.
    function deriveAccent(accent, isNight) {
        accent = Qt.color(accent)
        const base = Qt.color(isNight ? "#141318" : "#f5f4f7")
        const light = Qt.color("#ffffff"), dark = Qt.color("#17151c")
        const onAccent = contrast(light, accent) >= 4.5 ? light
                       : contrast(dark, accent) >= 4.5 ? dark
                       : contrast(light, accent) >= contrast(dark, accent) ? light : dark
        const lighter = Qt.colorEqual(onAccent, dark)
        const toward = isNight ? "#ffffff" : "#000000"
        let text = accent
        let t = 0
        while (contrast(text, base) < 4.5 && t < 1) {
            t = Math.min(1, t + 0.02)
            text = mix(accent, toward, t)
        }
        const disabled = mix(base, accent, 0.35)
        return {
            hover: mix(accent, isNight || lighter ? "#ffffff" : "#000000", 0.12),
            pressed: mix(accent, lighter ? "#ffffff" : "#000000", isNight ? 0.12 : 0.24),
            text: text,
            disabled: disabled,
            onAccent: onAccent
        }
    }

    // A status name ("success", "caution", "critical", "info") as a colour
    function statusColor(status) {
        switch (status) {
        case "success": return success
        case "caution": case "warning": return caution
        case "critical": case "error": return critical
        case "info": case "informational": return info
        }
        return textSecondary
    }
}
