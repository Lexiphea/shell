pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

PageBase {
    id: root

    title: Tr.tr("Launcher")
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
            checked: Config.launcher.enabled
            onToggled: GlobalConfig.launcher.enabled = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Show on hover")
            subtext: Tr.tr("Reveal when the cursor reaches the screen edge")
            checked: Config.launcher.showOnHover
            onToggled: GlobalConfig.launcher.showOnHover = checked
        }

        // Display
        SectionHeader {
            text: Tr.tr("Display")
        }

        StepperRow {
            first: true
            label: Tr.tr("Max items shown")
            value: Config.launcher.maxShown
            from: 1
            to: 20
            onMoved: v => GlobalConfig.launcher.maxShown = v
        }

        StepperRow {
            label: Tr.tr("Max wallpapers")
            value: Config.launcher.maxWallpapers
            from: 1
            to: 30
            onMoved: v => GlobalConfig.launcher.maxWallpapers = v
        }

        StepperRow {
            last: true
            label: Tr.tr("Drag threshold")
            subtext: Tr.tr("Pixels dragged before the launcher opens")
            value: Config.launcher.dragThreshold
            to: 200
            stepSize: 5
            onMoved: v => GlobalConfig.launcher.dragThreshold = v
        }

        // Behaviour
        SectionHeader {
            text: Tr.tr("Behaviour")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Vim keybinds")
            subtext: Tr.tr("Navigate results with Ctrl+hjkl")
            checked: GlobalConfig.launcher.vimKeybinds
            onToggled: GlobalConfig.launcher.vimKeybinds = checked
        }

        ToggleRow {
            text: Tr.tr("Enable dangerous actions")
            subtext: Tr.tr("Allow actions that shut down or log out")
            checked: GlobalConfig.launcher.enableDangerousActions
            onToggled: GlobalConfig.launcher.enableDangerousActions = checked
        }

        TextFieldRow {
            last: true
            label: Tr.tr("Field search prefix")
            icon: "manage_search"
            // TRANSLATORS: %1 is the prefix, e.g. @; the c and t after it are literal letters, leave them
            supportingText: Tr.tr("Add a letter to search one field, e.g. %1c for categories or %1t for terminal apps").arg(GlobalConfig.launcher.specialPrefix)
            value: GlobalConfig.launcher.specialPrefix
            onEdited: text => {
                if (text.trim())
                    GlobalConfig.launcher.specialPrefix = text.trim();
            }
        }

        // Actions
        SectionHeader {
            text: Tr.tr("Actions")
        }

        ListEditor {
            function labelFor(item: var): string {
                return item.name ? Tr.trMarked(item.name) : Tr.trCtx("Unnamed", "launcher action with no name");
            }

            function toggledFor(item: var): bool {
                return item.enabled;
            }

            first: true
            values: GlobalConfig.launcher.actions.values
            onItemMoved: (from, to) => GlobalConfig.launcher.actions.move(from, to)
            onItemRemoved: index => GlobalConfig.launcher.actions.remove(index)
            onItemToggled: (index, checked) => GlobalConfig.launcher.actions.at(index).enabled = checked
            onItemClicked: index => root.nState.openSubPage("launcherAction", {
                    index
                })
        }

        RowButton {
            last: true
            icon: "add"
            text: Tr.tr("Add action")
            onClicked: {
                GlobalConfig.launcher.actions.insert({
                    name: Tr.mark("New action"),
                    icon: "bolt"
                });
                root.nState.openSubPage("launcherAction", {
                    index: GlobalConfig.launcher.actions.values.length - 1
                });
            }
        }
    }
}
