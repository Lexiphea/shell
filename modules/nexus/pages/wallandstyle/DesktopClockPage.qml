pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components.controls
import qs.modules.nexus.common

PageBase {
    id: root

    // Values match the position states in modules/background/Background.qml
    readonly property list<MenuItem> positionItems: [
        MenuItem {
            text: Tr.tr("Top left")
            value: "top-left"
        },
        MenuItem {
            text: Tr.tr("Top centre")
            value: "top-center"
        },
        MenuItem {
            text: Tr.tr("Top right")
            value: "top-right"
        },
        MenuItem {
            text: Tr.tr("Middle left")
            value: "middle-left"
        },
        MenuItem {
            text: Tr.tr("Centre")
            value: "middle-center"
        },
        MenuItem {
            text: Tr.tr("Middle right")
            value: "middle-right"
        },
        MenuItem {
            text: Tr.tr("Bottom left")
            value: "bottom-left"
        },
        MenuItem {
            text: Tr.tr("Bottom centre")
            value: "bottom-center"
        },
        MenuItem {
            text: Tr.tr("Bottom right")
            value: "bottom-right"
        }
    ]

    title: Tr.tr("Desktop clock")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // General
        SectionHeader {
            first: true
            text: Tr.tr("General")
        }

        ToggleRow {
            first: true
            text: Tr.trCtx("Enabled", "toggle label")
            checked: GlobalConfig.background.desktopClock.enabled
            onToggled: GlobalConfig.background.desktopClock.enabled = checked
        }

        SelectRow {
            label: Tr.tr("Position")
            menuItems: root.positionItems
            active: root.positionItems.find(i => i.value === GlobalConfig.background.desktopClock.position) ?? null
            onSelected: item => GlobalConfig.background.desktopClock.position = item.value
        }

        SliderRow {
            icon: "format_size"
            label: Tr.tr("Size")
            from: 0.5
            to: 3
            value: GlobalConfig.background.desktopClock.scale
            onMoved: v => GlobalConfig.background.desktopClock.scale = v
        }

        ToggleRow {
            last: true
            text: Tr.tr("Invert colours")
            subtext: Tr.tr("Use the opposite theme's colours for contrast against the wallpaper")
            checked: GlobalConfig.background.desktopClock.invertColors
            onToggled: GlobalConfig.background.desktopClock.invertColors = checked
        }

        // Background
        SectionHeader {
            text: Tr.tr("Background")
        }

        ToggleRow {
            first: true
            last: !GlobalConfig.background.desktopClock.background.enabled
            text: Tr.tr("Show background")
            checked: GlobalConfig.background.desktopClock.background.enabled
            onToggled: GlobalConfig.background.desktopClock.background.enabled = checked
        }

        ToggleRow {
            visible: GlobalConfig.background.desktopClock.background.enabled
            text: Tr.tr("Blur")
            checked: GlobalConfig.background.desktopClock.background.blur
            onToggled: GlobalConfig.background.desktopClock.background.blur = checked
        }

        SliderRow {
            visible: GlobalConfig.background.desktopClock.background.enabled
            last: true
            icon: "opacity"
            label: Tr.tr("Opacity")
            value: GlobalConfig.background.desktopClock.background.opacity
            onMoved: v => GlobalConfig.background.desktopClock.background.opacity = v
        }

        // Shadow
        SectionHeader {
            text: Tr.tr("Shadow")
        }

        ToggleRow {
            first: true
            last: !GlobalConfig.background.desktopClock.shadow.enabled
            text: Tr.tr("Show shadow")
            checked: GlobalConfig.background.desktopClock.shadow.enabled
            onToggled: GlobalConfig.background.desktopClock.shadow.enabled = checked
        }

        SliderRow {
            visible: GlobalConfig.background.desktopClock.shadow.enabled
            icon: "opacity"
            label: Tr.tr("Opacity")
            value: GlobalConfig.background.desktopClock.shadow.opacity
            onMoved: v => GlobalConfig.background.desktopClock.shadow.opacity = v
        }

        SliderRow {
            visible: GlobalConfig.background.desktopClock.shadow.enabled
            last: true
            icon: "blur_on"
            label: Tr.tr("Blur")
            value: GlobalConfig.background.desktopClock.shadow.blur
            onMoved: v => GlobalConfig.background.desktopClock.shadow.blur = v
        }
    }
}
