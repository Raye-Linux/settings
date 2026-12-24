// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization: the desktop as it is now, drawn small, next to
// "Select a theme to apply" (Raye Night, Raye Day); the desktop style
// (Windows 11 or Windows 10 layout); then a card per page.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    title: i18nc("@title settings category", "Personalization")
    showBack: false

    AppearanceSettings { id: looks }
    BackgroundSettings { id: background }

    // the Raye wallpaper, what the themes are drawn over
    readonly property url rayeWallpaper: background.wallpapers.length > 0 ? background.wallpapers[0].preview : ""

    banner: Component {
        GridLayout {
            columns: width >= preview.implicitWidth + columnSpacing + 280 ? 2 : 1
            columnSpacing: Theme.s7
            rowSpacing: Theme.s5
            PersonalizationPreview {
                id: preview
                Layout.alignment: Qt.AlignTop
                windows10: shellLook.windows10
                image: background.mode === "picture" ? (background.previewImage.toString() !== "" ? background.previewImage : page.rayeWallpaper) : ""
                color: background.mode === "color" ? background.color : Theme.backdropSolid
            }
            ColumnLayout {
                Layout.fillWidth: true
                Layout.alignment: Qt.AlignTop
                spacing: Theme.s3
                Text {
                    Layout.fillWidth: true
                    wrapMode: Text.Wrap
                    text: i18nc("@title:group", "Select a theme to apply")
                    font: Theme.bodyStrong
                    color: Theme.text
                }
                ThemesChoice {
                    Layout.fillWidth: true
                    appearance: looks
                    wallpaper: page.rayeWallpaper
                }
            }
        }
    }

    ShellLook { id: shellLook }

    ComboCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-desktop-style"
        iconFallback: "preferences-desktop"
        title: i18nc("@label:listbox", "Desktop style")
        description: i18nc("@info", "The taskbar, Start and window corners, laid out like Windows 11, Windows 10 or Windows 7")
        searchId: "desktop-style"
        textRole: "text"
        valueRole: "value"
        model: [{ text: i18nc("@item:inlistbox desktop style", "Windows 11 style"), value: "windows11" },
                { text: i18nc("@item:inlistbox desktop style", "Windows 10 style"), value: "windows10" },
                { text: i18nc("@item:inlistbox desktop style", "Windows 7 style (new)"), value: "windows7" },
                { text: i18nc("@item:inlistbox desktop style, blue title bars and a green Start button", "Retro style (new)"), value: "retro" }]
        currentIndex: Math.max(0, indexOfValue(shellLook.look))
        onActivated: (index) => {
            const before = shellLook.look
            shellLook.look = model[index].value
            background.followLook(before, shellLook.look, Theme.night)
            currentIndex = Qt.binding(() => Math.max(0, indexOfValue(shellLook.look)))
        }
    }

    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-desktop"
        iconFallback: "preferences-desktop"
        title: i18nc("@title settings page", "Desktop environment")
        description: i18nc("@info", "KDE Plasma or Hyprland, the desktop you sign in to")
        target: "personalization/desktop"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-background"
        iconFallback: "preferences-desktop-wallpaper"
        title: i18nc("@title settings page", "Background")
        description: i18nc("@info", "Background picture, color, slideshow")
        target: "personalization/background"
    }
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
        iconName: "org.raye.settings-shapes"
        iconFallback: "preferences-desktop-theme"
        title: i18nc("@title settings page", "Shapes")
        description: i18nc("@info", "Corners, transparency, density, animation speed")
        target: "personalization/shapes"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-themes"
        iconFallback: "preferences-desktop-theme-global"
        title: i18nc("@title settings page", "Themes")
        description: i18nc("@info", "Raye Night, Raye Day and other themes")
        target: "personalization/themes"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-icons"
        iconFallback: "preferences-desktop-icons"
        title: i18nc("@title settings page", "Icons")
        description: i18nc("@info", "Your own picture for an app")
        target: "personalization/icons"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-my-look"
        iconFallback: "preferences-desktop-theme"
        title: i18nc("@title settings page", "My look")
        description: i18nc("@info", "Save, share or reset the whole look")
        target: "personalization/my-look"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-lock-screen"
        iconFallback: "system-lock-screen"
        title: i18nc("@title settings page", "Lock screen")
        description: i18nc("@info", "Lock and sign-in screen pictures, screen timeout")
        target: "personalization/lock-screen"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-text-input"
        iconFallback: "input-keyboard-virtual"
        title: i18nc("@title settings page", "Text input")
        description: i18nc("@info", "On-screen keyboard")
        target: "personalization/text-input"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-start"
        iconFallback: "start-here"
        title: i18nc("@title settings page", "Start")
        description: i18nc("@info", "Recent apps and items, folders")
        target: "personalization/start"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-taskbar"
        iconFallback: "configure"
        title: i18nc("@title settings page", "Taskbar")
        description: i18nc("@info", "Taskbar behaviors, system pins")
        target: "personalization/taskbar"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-window-frames"
        iconFallback: "preferences-system-windows"
        title: i18nc("@title settings page", "Title bars and borders")
        description: i18nc("@info", "Window buttons, border width and color")
        target: "personalization/window-frames"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-fonts"
        iconFallback: "preferences-desktop-font"
        title: i18nc("@title settings page", "Fonts")
        description: i18nc("@info", "Install, manage")
        target: "personalization/fonts"
    }
    NavCard {
        Layout.fillWidth: true
        iconName: "org.raye.settings-sounds"
        iconFallback: "preferences-desktop-notification"
        title: i18nc("@title settings page", "Sounds")
        description: i18nc("@info", "Sounds the system plays")
        target: "personalization/sounds"
    }
}
