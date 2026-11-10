pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

PageBase {
    id: root

    title: Tr.tr("Audio visualiser")
    isSubPage: true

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
            subtext: Tr.tr("Show audio bars on the desktop")
            checked: Config.background.visualiser.enabled
            onToggled: GlobalConfig.background.visualiser.enabled = checked
        }

        ToggleRow {
            text: Tr.tr("Auto-hide")
            subtext: Tr.tr("Hide when the workspace has tiled windows")
            checked: Config.background.visualiser.autoHide
            onToggled: GlobalConfig.background.visualiser.autoHide = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Blur")
            subtext: Tr.tr("Blur the wallpaper behind the bars")
            checked: Config.background.visualiser.blur
            onToggled: GlobalConfig.background.visualiser.blur = checked
        }

        // Appearance
        SectionHeader {
            text: Tr.tr("Appearance")
        }

        SliderRow {
            first: true
            icon: "rounded_corner"
            label: Tr.tr("Bar rounding")
            from: 0
            to: 2
            value: GlobalConfig.background.visualiser.rounding
            onMoved: v => GlobalConfig.background.visualiser.rounding = v
        }

        SliderRow {
            last: true
            icon: "space_bar"
            label: Tr.tr("Bar spacing")
            from: 0
            to: 3
            value: GlobalConfig.background.visualiser.spacing
            onMoved: v => GlobalConfig.background.visualiser.spacing = v
        }
    }
}
