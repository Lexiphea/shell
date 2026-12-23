pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.controls
import qs.components.images
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    // The empty and "caelestia" values are presets; anything else is a custom icon name or path
    property bool customLogo: !["", "caelestia"].includes(GlobalConfig.general.logo)

    readonly property list<MenuItem> logoItems: [
        MenuItem {
            text: Tr.tr("Distribution")
            value: ""
        },
        MenuItem {
            text: Tr.tr("Caelestia")
            value: "caelestia"
        },
        MenuItem {
            text: Tr.trCtx("Custom", "system logo")
            value: "custom"
        }
    ]

    function status(enabled: bool): string {
        return enabled ? Tr.trCtx("Enabled", "panel status") : Tr.trCtx("Disabled", "panel status");
    }

    title: Tr.tr("Wallpaper & style")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.large

        ClipRect {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: {
                const screen = root.nState.screen;
                return implicitHeight / screen.height * screen.width;
            }
            implicitHeight: {
                const screen = root.nState.screen;
                const cWidth = root.cappedWidth;
                return Math.min(Math.round(cWidth * 0.4), cWidth / screen.width * screen.height);
            }

            color: Colours.tPalette.m3surfaceContainer
            radius: Tokens.rounding.large

            Loader {
                anchors.centerIn: parent
                opacity: Config.background.wallpaperEnabled ? 0 : 1
                active: opacity > 0

                sourceComponent: ColumnLayout {
                    spacing: Tokens.spacing.extraSmall

                    MaterialIcon {
                        Layout.alignment: Qt.AlignHCenter
                        text: "hide_image"
                        color: Colours.palette.m3onSurfaceVariant
                        fontStyle: Tokens.font.icon.extraLarge
                    }

                    StyledText {
                        Layout.alignment: Qt.AlignHCenter
                        text: Tr.tr("Wallpaper disabled")
                        color: Colours.palette.m3onSurfaceVariant
                        font: Tokens.font.body.large
                    }
                }

                Behavior on opacity {
                    Anim {
                        type: Anim.SlowEffects
                    }
                }
            }

            WallpaperImage {
                anchors.fill: parent
                opacity: Config.background.wallpaperEnabled ? 1 : 0
                playing: !ShellState.locked

                Behavior on opacity {
                    Anim {
                        type: Anim.SlowEffects
                    }
                }
            }
        }

        IconTextButton {
            Layout.alignment: Qt.AlignHCenter
            icon: "wallpaper"
            text: Tr.tr("Wallpapers")
            font: Tokens.font.body.large
            isRound: true
            shapeMorph: true
            type: IconTextButton.Tonal
            horizontalPadding: Tokens.padding.extraLarge
            verticalPadding: Tokens.padding.medium
            disabled: !Config.background.wallpaperEnabled
            onClicked: root.nState.openSubPage("wallpapers")
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing.extraSmall / 2

            SectionHeader {
                first: true
                text: Tr.tr("Wallpaper")
            }

            ToggleRow {
                first: true
                text: Tr.tr("Display wallpaper")
                checked: Config.background.wallpaperEnabled
                onToggled: GlobalConfig.background.wallpaperEnabled = checked
            }

            TextFieldRow {
                last: true
                label: Tr.tr("Wallpaper folder")
                icon: "folder"
                value: GlobalConfig.paths.wallpaperDir
                onEdited: text => {
                    if (text.trim())
                        GlobalConfig.paths.wallpaperDir = text.trim();
                }
            }

            SectionHeader {
                text: Tr.tr("Colours")
            }

            ToggleRow {
                first: true
                text: Tr.tr("Dark theme")
                checked: !Colours.light
                onToggled: Colours.setMode(checked ? "dark" : "light")
            }

            ToggleRow {
                last: !Colours.transparency.enabled
                text: Tr.tr("Transparency")
                checked: Colours.transparency.enabled
                onToggled: GlobalConfig.appearance.transparency.enabled = checked
            }

            SliderRow {
                visible: Colours.transparency.enabled
                icon: "opacity"
                label: Tr.tr("Base opacity")
                value: GlobalConfig.appearance.transparency.base
                onMoved: v => GlobalConfig.appearance.transparency.base = v
            }

            SliderRow {
                visible: Colours.transparency.enabled
                last: true
                icon: "layers"
                label: Tr.tr("Layer opacity")
                value: GlobalConfig.appearance.transparency.layers
                onMoved: v => GlobalConfig.appearance.transparency.layers = v
            }

            SectionHeader {
                text: Tr.tr("Layout")
            }

            SliderRow {
                first: true
                icon: "rounded_corner"
                label: Tr.tr("Corner rounding")
                to: 2
                value: GlobalConfig.appearance.rounding.scale
                onMoved: v => GlobalConfig.appearance.rounding.scale = v
            }

            SliderRow {
                icon: "space_bar"
                label: Tr.tr("Spacing")
                to: 2
                value: GlobalConfig.appearance.spacing.scale
                onMoved: v => GlobalConfig.appearance.spacing.scale = v
            }

            SliderRow {
                icon: "padding"
                label: Tr.tr("Padding")
                from: 0.5
                to: 2
                value: GlobalConfig.appearance.padding.scale
                onMoved: v => GlobalConfig.appearance.padding.scale = v
            }

            SliderRow {
                last: true
                icon: "animation"
                label: Tr.tr("Panel stretch when animating")
                to: 2
                value: GlobalConfig.appearance.deformScale
                onMoved: v => GlobalConfig.appearance.deformScale = v
            }

            SectionHeader {
                text: Tr.tr("Screen border")
            }

            StepperRow {
                first: true
                label: Tr.tr("Thickness")
                subtext: Tr.tr("Width of the frame around the screen edges")
                value: GlobalConfig.border.thickness
                to: 50
                onMoved: v => GlobalConfig.border.thickness = v
            }

            StepperRow {
                last: true
                label: Tr.tr("Rounding")
                subtext: Tr.tr("Radius of the inner corners of the frame")
                value: GlobalConfig.border.rounding
                to: 100
                onMoved: v => GlobalConfig.border.rounding = v
            }

            SectionHeader {
                text: Tr.tr("Logo")
            }

            SelectRow {
                first: true
                last: !root.customLogo
                label: Tr.tr("System logo")
                subtext: Tr.tr("Shown in the taskbar and on the lock screen")
                menuItems: root.logoItems
                active: root.logoItems.find(i => i.value === (root.customLogo ? "custom" : GlobalConfig.general.logo))
                onSelected: item => {
                    root.customLogo = item.value === "custom";
                    if (!root.customLogo)
                        GlobalConfig.general.logo = item.value;
                }
            }

            TextFieldRow {
                visible: root.customLogo
                last: true
                label: Tr.tr("Icon name or image path")
                icon: "image"
                value: GlobalConfig.general.logo
                onEdited: text => GlobalConfig.general.logo = text.trim()
            }

            SectionHeader {
                text: Tr.tr("Desktop")
            }

            ToggleRow {
                first: true
                text: Tr.tr("Focus glow")
                subtext: Tr.tr("Dithered dot-matrix shimmer around the focused window")
                checked: Config.focusGlow.enabled
                onToggled: GlobalConfig.focusGlow.enabled = checked
            }

            NavRow {
                icon: "schedule"
                text: Tr.tr("Desktop clock")
                subtext: root.status(Config.background.desktopClock.enabled)
                onClicked: root.nState.openSubPage("desktopClock")
            }

            NavRow {
                last: true
                icon: "graphic_eq"
                text: Tr.tr("Audio visualiser")
                subtext: root.status(Config.background.visualiser.enabled)
                onClicked: root.nState.openSubPage("visualiser")
            }
        }
    }
}
