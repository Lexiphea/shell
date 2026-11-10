pragma ComponentBehavior: Bound

import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components.controls
import qs.modules.nexus.common

PageBase {
    id: root

    // Ordered to match config::BarWorkspaceDisplay
    readonly property list<MenuItem> displayItems: [
        MenuItem {
            text: Tr.trCtx("Shapes", "workspace display")
            value: BarWorkspaceDisplay.Shapes
        },
        MenuItem {
            text: Tr.trCtx("Text", "workspace display")
            value: BarWorkspaceDisplay.Text
        },
        MenuItem {
            text: Tr.trCtx("Icons", "workspace display")
            value: BarWorkspaceDisplay.Icons
        }
    ]

    // Ordered to match config::BarWorkspaceCapitalisation
    readonly property list<MenuItem> capitalisationItems: [
        MenuItem {
            text: Tr.trCtx("As named", "workspace capitalisation")
            value: BarWorkspaceCapitalisation.Preserve
        },
        MenuItem {
            text: Tr.trCtx("Uppercase", "workspace capitalisation")
            value: BarWorkspaceCapitalisation.Upper
        },
        MenuItem {
            text: Tr.trCtx("Lowercase", "workspace capitalisation")
            value: BarWorkspaceCapitalisation.Lower
        }
    ]

    title: Tr.tr("Workspaces")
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

        StepperRow {
            first: true
            // TRANSLATORS: the number of workspaces shown on the bar
            label: Tr.trCtx("Shown", "bar workspaces")
            subtext: Tr.tr("Number of workspaces displayed")
            value: Config.bar.workspaces.shown
            from: 1
            to: 20
            stepSize: 1
            onMoved: v => GlobalConfig.bar.workspaces.shown = v
        }

        ToggleRow {
            text: Tr.trCtx("Active indicator", "bar workspaces")
            checked: Config.bar.workspaces.activeIndicator
            onToggled: GlobalConfig.bar.workspaces.activeIndicator = checked
        }

        ToggleRow {
            text: Tr.trCtx("Active trail", "bar workspaces")
            checked: Config.bar.workspaces.activeTrail
            onToggled: GlobalConfig.bar.workspaces.activeTrail = checked
        }

        ToggleRow {
            text: Tr.trCtx("Occupied background", "bar workspaces")
            checked: Config.bar.workspaces.occupiedBg
            onToggled: GlobalConfig.bar.workspaces.occupiedBg = checked
        }

        ToggleRow {
            text: Tr.trCtx("Show unoccupied", "bar workspaces")
            subtext: Tr.tr("Show workspaces that are inactive and empty")
            checked: Config.bar.workspaces.showUnoccupied
            onToggled: GlobalConfig.bar.workspaces.showUnoccupied = checked
        }

        ToggleRow {
            text: Tr.trCtx("Per monitor", "bar workspaces")
            subtext: Tr.tr("Hide workspaces not on the current monitor")
            checked: Config.bar.workspaces.perMonitor
            onToggled: GlobalConfig.bar.workspaces.perMonitor = checked
        }

        ToggleRow {
            text: Tr.trCtx("Show windows", "bar workspaces")
            subtext: Tr.tr("Show icons of open windows on each workspace")
            checked: Config.bar.workspaces.showWindows
            onToggled: GlobalConfig.bar.workspaces.showWindows = checked
        }

        ToggleRow {
            text: Tr.trCtx("Windows on special workspaces", "bar workspaces")
            checked: Config.bar.workspaces.showWindowsOnSpecialWorkspaces
            onToggled: GlobalConfig.bar.workspaces.showWindowsOnSpecialWorkspaces = checked
        }

        StepperRow {
            last: true
            // TRANSLATORS: maximum number of window icons shown per workspace
            label: Tr.trCtx("Max window icons", "bar workspaces")
            value: Config.bar.workspaces.maxWindowIcons
            from: 0
            to: 20
            stepSize: 1
            onMoved: v => GlobalConfig.bar.workspaces.maxWindowIcons = v
        }

        // Display
        SectionHeader {
            text: Tr.tr("Display")
        }

        NavRow {
            first: true
            icon: "interests"
            text: Tr.tr("Icon rules")
            subtext: Tr.tr("Icons for workspaces, special workspaces and windows")
            onClicked: root.nState.openSubPage(14)
        }

        SelectRow {
            label: Tr.tr("Workspaces")
            subtext: Tr.tr("How each workspace is drawn")
            menuItems: root.displayItems
            active: root.displayItems[Config.bar.workspaces.displayType]
            onSelected: item => GlobalConfig.bar.workspaces.displayType = item.value
        }

        SelectRow {
            last: Config.bar.workspaces.displayType !== BarWorkspaceDisplay.Text
            label: Tr.tr("Special workspaces")
            subtext: Tr.tr("How scratchpads and other special workspaces are drawn")
            menuItems: root.displayItems
            active: root.displayItems[Config.bar.workspaces.specialDisplayType]
            onSelected: item => GlobalConfig.bar.workspaces.specialDisplayType = item.value
        }

        // Labels only apply to the text display; empty labels fall back to the workspace name
        TextFieldRow {
            visible: Config.bar.workspaces.displayType === BarWorkspaceDisplay.Text
            label: Tr.tr("Label")
            supportingText: Tr.tr("Shown for every workspace; leave empty to show its name")
            value: GlobalConfig.bar.workspaces.label
            onEdited: text => GlobalConfig.bar.workspaces.label = text
        }

        TextFieldRow {
            visible: Config.bar.workspaces.displayType === BarWorkspaceDisplay.Text
            label: Tr.tr("Occupied label")
            supportingText: Tr.tr("Shown for workspaces with windows")
            value: GlobalConfig.bar.workspaces.occupiedLabel
            onEdited: text => GlobalConfig.bar.workspaces.occupiedLabel = text
        }

        TextFieldRow {
            visible: Config.bar.workspaces.displayType === BarWorkspaceDisplay.Text
            label: Tr.tr("Active label")
            supportingText: Tr.tr("Shown for the focused workspace")
            value: GlobalConfig.bar.workspaces.activeLabel
            onEdited: text => GlobalConfig.bar.workspaces.activeLabel = text
        }

        SelectRow {
            visible: Config.bar.workspaces.displayType === BarWorkspaceDisplay.Text
            last: true
            label: Tr.tr("Name capitalisation")
            subtext: Tr.tr("Applies when a workspace shows its name")
            menuItems: root.capitalisationItems
            active: root.capitalisationItems[Config.bar.workspaces.capitalisation]
            onSelected: item => GlobalConfig.bar.workspaces.capitalisation = item.value
        }
    }
}
