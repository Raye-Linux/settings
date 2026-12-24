// SPDX-License-Identifier: GPL-3.0-or-later
// Personalization > Taskbar: the buttons on the taskbar, the tray icons
// and how the taskbar behaves, in the order Windows shows them. Every
// change is made at once on the running taskbars.
//
// Switches and boxes follow `checked` rather than `toggled`: a screen
// reader's toggle action changes `checked` without a `toggled` signal.
// When the setting already says the same, nothing is written.
import QtQuick
import QtQuick.Layouts
import org.raye.settings

PageScaffold {
    id: page

    crumbs: [{ text: i18nc("@title settings category", "Personalization"), target: "personalization" },
             { text: i18nc("@title settings page", "Taskbar") }]

    TaskbarSettings { id: taskbar }
    MyLook { id: myLook }

    // a search result on a row inside a closed expander opens it first
    Connections {
        target: Router
        function onAnchorRequested(anchor) {
            if (["taskbar-style", "taskbar-order", "start-logo"].indexOf(anchor) >= 0)
                looks.expanded = true
            else if (["clock-date", "clock-one-line", "clock-focus-timer"].indexOf(anchor) >= 0)
                clockLook.expanded = true
            else if (["search", "task-view", "notification-bell", "widgets"].indexOf(anchor) >= 0)
                items.expanded = true
            else if (["taskbar-alignment", "taskbar-position", "icon-size", "bar-height", "auto-hide", "badges", "battery-percent", "flashing", "all-displays",
                      "multi-display-apps", "show-desktop-corner", "combine"].indexOf(anchor) >= 0)
                behaviours.expanded = true
        }
    }

    // On Hyprland there is no Plasma panel to reach: Raye's own taskbar
    // there takes the alignment, size, height, auto-hide and display rows,
    // and the rows only Plasma's taskbar has are not shown.
    readonly property bool plasmaRows: !taskbar.hyprland

    PlasmaOnlyNote {
        objectName: "hyprlandNote"
        text: i18nc("@info", "On Hyprland, the taskbar follows the alignment, location, size, height and auto-hide settings below. Its other options are available on KDE Plasma.")
    }

    InfoBar {
        objectName: "unreachableBar"
        Layout.fillWidth: true
        visible: taskbar.ready && !taskbar.available && !taskbar.hyprland
        severity: "warning"
        title: i18n("Taskbar")
        message: i18n("Raye can't reach the taskbar right now. Your changes will apply once it's back.")
        closable: false
    }

    Expander {
        id: looks
        objectName: "taskbarLook"
        visible: page.plasmaRows && taskbar.lookAvailable
        expanded: true
        searchId: "taskbar-look"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "preferences-desktop"
        title: i18n("Taskbar look")
        description: i18n("Floating or attached, the order of its items, and the Start button")

        ExpanderRow {
            searchId: "taskbar-style"
            title: i18n("Taskbar style")
            description: i18nc("@info", "A floating taskbar keeps a gap to the edges of the screen, and joins them when a window touches it")
            ComboBox {
                objectName: "styleChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["attached", "floating"]
                model: [i18nc("@item taskbar style", "Attached"), i18nc("@item taskbar style", "Floating")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.style))
                Accessible.name: i18n("Taskbar style") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.style = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "start-logo"
            title: i18n("Start button")
            enabled: taskbar.rayeStart
            ComboBox {
                objectName: "logoChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["eye", "triangle", "dots", "ring", "star"]
                model: [i18nc("@item picture on the Start button", "Raye logo"), i18nc("@item picture on the Start button", "Triangle"),
                        i18nc("@item picture on the Start button", "Dots"), i18nc("@item picture on the Start button", "Ring"),
                        i18nc("@item picture on the Start button", "Star")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.logo))
                Accessible.name: i18n("Start button") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.logo = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "taskbar-order"
            title: i18n("Order of the items")
            description: i18nc("@info", "Drag an item to its new place")
        }
        OrderStrip {
            objectName: "taskbarOrder"
            label: i18nc("@label", "Order of the taskbar items")
            items: ["start", "apps", "tray", "quick", "clock"]
            names: ({
                start: i18nc("@label an item of the taskbar", "Start and search"),
                apps: i18nc("@label an item of the taskbar", "Apps"),
                tray: i18nc("@label an item of the taskbar", "Hidden icons"),
                quick: i18nc("@label an item of the taskbar", "Network, sound, battery"),
                clock: i18nc("@label an item of the taskbar", "Clock")
            })
            icons: ({ start: "raye-eye", apps: "org.raye.settings-apps", tray: "glyph:chevron-up", quick: "org.raye.settings-sound", clock: "org.raye.settings-time" })
            Layout.fillWidth: true
            Layout.leftMargin: Theme.cardTextLeft
            Layout.rightMargin: Theme.cardPadding
            Layout.bottomMargin: Theme.cardPadding
            order: taskbar.order
            onMoved: order => {
                myLook.remember("taskbar")
                taskbar.order = order
            }
        }
    }

    Expander {
        id: clockLook
        objectName: "clockLook"
        visible: page.plasmaRows && taskbar.lookAvailable && taskbar.rayeClock
        searchId: "taskbar-clock"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "clock"
        title: i18n("Clock on the taskbar")
        description: i18n("How the date and the time are written")

        ExpanderRow {
            searchId: "clock-date"
            title: i18n("Date format")
            ComboBox {
                objectName: "dateChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["short", "weekday", "medium", "long", "iso"]
                // each choice is today's date, written that way
                readonly property date today: new Date()
                readonly property bool monthFirst: /^[^d]*M/.test(Qt.locale().dateFormat(Locale.ShortFormat))
                model: [today.toLocaleDateString(Qt.locale(), Locale.ShortFormat),
                        today.toLocaleDateString(Qt.locale(), "ddd d"),
                        today.toLocaleDateString(Qt.locale(), monthFirst ? "ddd, MMM d" : "ddd d MMM"),
                        today.toLocaleDateString(Qt.locale(), Locale.LongFormat),
                        today.toLocaleDateString(Qt.locale(), "yyyy-MM-dd")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.clockDate))
                Accessible.name: i18n("Date format") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.clockDate = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "clock-one-line"
            title: i18nc("@option:check", "Date and time on one line")
            NotificationsCheckBox {
                text: i18nc("@option:check", "Date and time on one line")
                contentItem: Item {}
                checked: taskbar.clockOneLine
                onCheckedChanged: if (checked !== taskbar.clockOneLine) {
                    myLook.remember("taskbar")
                    taskbar.clockOneLine = checked
                }
            }
        }
        ExpanderRow {
            searchId: "clock-focus-timer"
            title: i18nc("@option:check", "Focus timer under the calendar")
            NotificationsCheckBox {
                text: i18nc("@option:check", "Focus timer under the calendar")
                contentItem: Item {}
                checked: taskbar.focusTimer
                onCheckedChanged: if (checked !== taskbar.focusTimer) {
                    myLook.remember("taskbar")
                    taskbar.focusTimer = checked
                }
            }
        }
    }

    Expander {
        id: items
        objectName: "taskbarItems"
        visible: page.plasmaRows
        expanded: true
        searchId: "taskbar-items"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "preferences-desktop"
        title: i18n("Taskbar items")
        description: i18n("Show or hide buttons that appear on the taskbar")

        ExpanderRow {
            searchId: "search"
            title: i18n("Search")
            enabled: taskbar.available
            // Raye's Start draws all four styles, the stock one only the icon
            ComboBox {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                visible: taskbar.rayeStart
                readonly property var modes: ["hidden", "icon", "iconlabel", "box"]
                model: [i18nc("@item search on the taskbar", "Hide"), i18nc("@item search on the taskbar", "Search icon only"),
                        i18nc("@item search on the taskbar", "Search icon and label"), i18nc("@item search on the taskbar", "Search box")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.search))
                Accessible.name: i18n("Search") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.search = modes[index]
                }
            }
            ComboBox {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                visible: !taskbar.rayeStart
                readonly property var modes: ["hidden", "icon"]
                model: [i18nc("@item search on the taskbar", "Hide"), i18nc("@item search on the taskbar", "Search icon only")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.search))
                Accessible.name: i18n("Search") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.search = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "task-view"
            title: i18n("Task view")
            enabled: taskbar.available
            Text {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                text: taskbar.taskView ? i18nc("@label a setting that is on", "On") : i18nc("@label a setting that is off", "Off")
                font: Theme.body
                color: parent && parent.enabled ? Theme.text : Theme.textDisabled
                Accessible.ignored: true
            }
            ToggleSwitch {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                text: i18n("Task view")
                checked: taskbar.taskView
                onCheckedChanged: if (checked !== taskbar.taskView) {
                    myLook.remember("taskbar")
                    taskbar.taskView = checked
                }
            }
        }
        ExpanderRow {
            searchId: "notification-bell"
            visible: taskbar.rayeClock
            title: i18n("Notification bell")
            description: i18n("Without it, Win+N opens your notifications")
            Text {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                text: taskbar.bell ? i18nc("@label a setting that is on", "On") : i18nc("@label a setting that is off", "Off")
                font: Theme.body
                color: Theme.text
                Accessible.ignored: true
            }
            ToggleSwitch {
                objectName: "bellSwitch"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                text: i18n("Notification bell")
                checked: taskbar.bell
                onCheckedChanged: if (checked !== taskbar.bell) {
                    myLook.remember("taskbar")
                    taskbar.bell = checked
                }
            }
        }
    }

    Expander {
        id: trayIcons
        objectName: "trayIcons"
        visible: page.plasmaRows
        searchId: "system-tray-icons"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "preferences-desktop"
        title: i18n("System tray icons")
        description: i18n("Show or hide system tray icons")

        Repeater {
            model: taskbar.systemIcons
            delegate: ExpanderRow {
                required property var modelData
                title: modelData.name
                enabled: taskbar.available
                ToggleSwitch {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    text: modelData.name
                    checked: modelData.on
                    onCheckedChanged: if (checked !== modelData.on) taskbar.setSystemIcon(modelData.id, checked)
                }
            }
        }
    }

    Expander {
        id: otherIcons
        objectName: "otherTrayIcons"
        visible: page.plasmaRows
        searchId: "other-tray-icons"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "preferences-desktop"
        title: i18n("Other system tray icons")
        description: i18n("Show or hide additional system tray icons")

        ExpanderRow {
            visible: taskbar.otherIcons.length === 0
            title: i18n("Apps that put an icon in the system tray show up here.")
        }
        Repeater {
            model: taskbar.otherIcons
            delegate: ExpanderRow {
                required property var modelData
                title: modelData.name
                description: modelData.on ? i18n("Always on the taskbar") : i18n("In the hidden icons menu")
                enabled: taskbar.available
                ToggleSwitch {
                    anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                    text: modelData.name
                    checked: modelData.on
                    onCheckedChanged: if (checked !== modelData.on) taskbar.setOtherIcon(modelData.id, checked)
                }
            }
        }
    }

    Expander {
        id: behaviours
        searchId: "taskbar-behaviors"
        iconName: "org.raye.settings-taskbar"
        iconFallback: "preferences-desktop"
        title: i18n("Taskbar behaviors")
        description: i18n("Taskbar alignment, badges, automatically hide, and multiple displays")

        ExpanderRow {
            searchId: "taskbar-alignment"
            title: i18n("Taskbar alignment")
            description: i18nc("@info", "Icons on the left or in the center, in either desktop style")
            enabled: taskbar.layoutAvailable
            ComboBox {
                objectName: "alignmentChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["center", "left"]
                model: [i18nc("@item taskbar alignment", "Center"), i18nc("@item taskbar alignment", "Left")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.alignment))
                Accessible.name: i18n("Taskbar alignment") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.alignment = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "taskbar-position"
            title: i18n("Taskbar location on screen")
            description: i18nc("@info", "Bottom, top, left or right edge of the screen")
            enabled: taskbar.layoutAvailable
            ComboBox {
                objectName: "positionChoice"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var edges: ["bottom", "top", "left", "right"]
                model: [i18nc("@item taskbar location", "Bottom"), i18nc("@item taskbar location", "Top"),
                        i18nc("@item taskbar location", "Left"), i18nc("@item taskbar location", "Right")]
                currentIndex: Math.max(0, edges.indexOf(taskbar.position))
                Accessible.name: i18n("Taskbar location on screen") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.position = edges[index]
                }
            }
        }
        ExpanderRow {
            searchId: "icon-size"
            title: i18n("Taskbar icon size")
            description: i18nc("@info", "%1 px", taskbar.iconSize)
            enabled: taskbar.rayeTasks || taskbar.hyprland
            Slider {
                objectName: "iconSizeSlider"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                width: Theme.sliderWidth
                from: 16
                to: 40
                stepSize: 2
                snapMode: Slider.SnapAlways
                value: taskbar.iconSize
                Accessible.name: i18n("Taskbar icon size")
                onMoved: {
                    myLook.remember("taskbar")
                    taskbar.iconSize = Math.round(value)
                }
            }
        }
        ExpanderRow {
            searchId: "bar-height"
            title: i18n("Taskbar height")
            description: i18nc("@info", "%1 px", taskbar.barHeight)
            enabled: taskbar.rayeTasks || taskbar.hyprland
            Slider {
                objectName: "barHeightSlider"
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                width: Theme.sliderWidth
                from: 40
                to: 72
                stepSize: 2
                snapMode: Slider.SnapAlways
                value: taskbar.barHeight
                Accessible.name: i18n("Taskbar height")
                onMoved: {
                    myLook.remember("taskbar")
                    taskbar.barHeight = Math.round(value)
                }
            }
        }
        ExpanderRow {
            searchId: "auto-hide"
            title: i18nc("@option:check", "Automatically hide the taskbar")
            enabled: taskbar.layoutAvailable
            NotificationsCheckBox {
                text: i18nc("@option:check", "Automatically hide the taskbar")
                contentItem: Item {}
                checked: taskbar.autoHide
                onCheckedChanged: if (checked !== taskbar.autoHide) {
                    myLook.remember("taskbar")
                    taskbar.autoHide = checked
                }
            }
        }
        ExpanderRow {
            searchId: "badges"
            visible: page.plasmaRows
            title: i18nc("@option:check", "Show badges on taskbar apps")
            description: taskbar.rayeTasks ? "" : i18n("Needs the Raye taskbar. Apps that count unread items show the count.")
            enabled: taskbar.available && taskbar.rayeTasks
            NotificationsCheckBox {
                text: i18nc("@option:check", "Show badges on taskbar apps")
                contentItem: Item {}
                checked: !taskbar.rayeTasks || taskbar.badges
                onCheckedChanged: if (taskbar.rayeTasks && checked !== taskbar.badges) {
                    myLook.remember("taskbar")
                    taskbar.badges = checked
                }
            }
        }
        ExpanderRow {
            searchId: "battery-percent"
            visible: page.plasmaRows && Router.has("battery")
            title: i18nc("@option:check", "Show the battery percentage on the taskbar")
            enabled: taskbar.available
            NotificationsCheckBox {
                text: i18nc("@option:check", "Show the battery percentage on the taskbar")
                contentItem: Item {}
                checked: taskbar.batteryPercent
                onCheckedChanged: if (checked !== taskbar.batteryPercent) {
                    myLook.remember("taskbar")
                    taskbar.batteryPercent = checked
                }
            }
        }
        ExpanderRow {
            searchId: "flashing"
            visible: page.plasmaRows
            title: i18nc("@option:check", "Show flashing on taskbar apps")
            description: taskbar.rayeTasks ? "" : i18n("Needs the Raye taskbar. An app that needs you lights up its button.")
            enabled: taskbar.available && taskbar.rayeTasks
            NotificationsCheckBox {
                text: i18nc("@option:check", "Show flashing on taskbar apps")
                contentItem: Item {}
                checked: !taskbar.rayeTasks || taskbar.flashing
                onCheckedChanged: if (taskbar.rayeTasks && checked !== taskbar.flashing) taskbar.flashing = checked
            }
        }
        ExpanderRow {
            searchId: "all-displays"
            title: i18nc("@option:check", "Show my taskbar on all displays")
            description: taskbar.severalDisplays ? "" : i18n("Connect another display to use this.")
            enabled: taskbar.severalDisplays
            NotificationsCheckBox {
                text: i18nc("@option:check", "Show my taskbar on all displays")
                contentItem: Item {}
                checked: taskbar.allDisplays
                onCheckedChanged: if (checked !== taskbar.allDisplays) taskbar.allDisplays = checked
            }
        }
        ExpanderRow {
            searchId: "multi-display-apps"
            title: i18n("When using multiple displays, show my taskbar apps on")
            enabled: taskbar.severalDisplays && taskbar.allDisplays
            ComboBox {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["all", "main-and-window", "window-only"]
                model: [i18nc("@item where taskbar buttons go", "All taskbars"),
                        i18nc("@item where taskbar buttons go", "Main taskbar and taskbar where window is open"),
                        i18nc("@item where taskbar buttons go", "Taskbar where window is open")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.multiDisplayButtons))
                Accessible.name: i18n("When using multiple displays, show my taskbar apps on") + ", " + displayText
                onActivated: (index) => taskbar.multiDisplayButtons = modes[index]
            }
        }
        ExpanderRow {
            searchId: "show-desktop-corner"
            visible: page.plasmaRows
            title: i18nc("@option:check", "Select the far corner of the taskbar to show the desktop")
            enabled: taskbar.available
            NotificationsCheckBox {
                text: i18nc("@option:check", "Select the far corner of the taskbar to show the desktop")
                contentItem: Item {}
                checked: taskbar.showDesktopCorner
                onCheckedChanged: if (checked !== taskbar.showDesktopCorner) {
                    myLook.remember("taskbar")
                    taskbar.showDesktopCorner = checked
                }
            }
        }
        ExpanderRow {
            searchId: "combine"
            visible: page.plasmaRows
            title: i18n("Combine taskbar buttons and hide labels")
            enabled: taskbar.available
            ComboBox {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["always", "full", "never"]
                model: [i18nc("@item combine taskbar buttons", "Always"),
                        i18nc("@item combine taskbar buttons", "When taskbar is full"),
                        i18nc("@item combine taskbar buttons", "Never")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.combine))
                Accessible.name: i18n("Combine taskbar buttons and hide labels") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.combine = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "small-buttons"
            visible: page.plasmaRows
            title: i18n("Show smaller taskbar buttons")
            description: taskbar.rayeTasks ? "" : i18n("Needs the Raye taskbar.")
            enabled: taskbar.available && taskbar.rayeTasks
            ComboBox {
                anchors.verticalCenter: parent ? parent.verticalCenter : undefined
                readonly property var modes: ["always", "full", "never"]
                model: [i18nc("@item smaller taskbar buttons", "Always"),
                        i18nc("@item smaller taskbar buttons", "When taskbar is full"),
                        i18nc("@item smaller taskbar buttons", "Never")]
                currentIndex: Math.max(0, modes.indexOf(taskbar.smallButtons))
                Accessible.name: i18n("Show smaller taskbar buttons") + ", " + displayText
                onActivated: (index) => {
                    myLook.remember("taskbar")
                    taskbar.smallButtons = modes[index]
                }
            }
        }
        ExpanderRow {
            searchId: "recent-searches"
            visible: page.plasmaRows
            title: i18nc("@option:check", "Show recent searches when I open search")
            description: taskbar.rayeStart ? "" : i18n("Needs the Raye Start menu.")
            enabled: taskbar.available && taskbar.rayeStart
            NotificationsCheckBox {
                text: i18nc("@option:check", "Show recent searches when I open search")
                contentItem: Item {}
                checked: !taskbar.rayeStart || taskbar.recentSearches
                onCheckedChanged: if (taskbar.rayeStart && checked !== taskbar.recentSearches) taskbar.recentSearches = checked
            }
        }
    }

    LookUndoRow {
        Layout.fillWidth: true
        Layout.topMargin: Theme.s4
        look: myLook
        part: "taskbar"
    }
}
