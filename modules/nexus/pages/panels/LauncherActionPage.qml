pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

// Edits launcher.actions[nState.editingItemIndex]
PageBase {
    id: root

    readonly property var action: GlobalConfig.launcher.actions.at(root.nState.editingItemIndex)

    title: Tr.tr("Launcher action")
    isSubPage: true

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        SectionHeader {
            first: true
            text: Tr.tr("General")
        }

        ToggleRow {
            first: true
            text: Tr.trCtx("Enabled", "toggle label")
            checked: root.action?.enabled ?? true
            onToggled: root.action.enabled = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Dangerous")
            subtext: Tr.tr("Hidden unless dangerous actions are enabled")
            checked: root.action?.dangerous ?? false
            onToggled: root.action.dangerous = checked
        }

        SectionHeader {
            text: Tr.tr("Details")
        }

        TextFieldRow {
            first: true
            label: Tr.tr("Name")
            icon: "label"
            value: root.action?.name ?? ""
            onEdited: text => root.action.name = text.trim()
        }

        TextFieldRow {
            label: Tr.tr("Description")
            icon: "notes"
            value: root.action?.description ?? ""
            onEdited: text => root.action.description = text.trim()
        }

        TextFieldRow {
            label: Tr.tr("Icon")
            icon: root.action?.icon || "category"
            supportingText: Tr.tr("Material Symbols icon name")
            value: root.action?.icon ?? ""
            onEdited: text => root.action.icon = text.trim()
        }

        TextFieldRow {
            last: true
            label: Tr.tr("Command")
            icon: "terminal"
            // TRANSLATORS: the words after "e.g." are literal commands, leave them untranslated
            supportingText: Tr.tr("Session actions run directly, e.g. reboot or suspend; also autocomplete wallpaper or setMode dark")
            value: Array.from(root.action?.command ?? []).join(" ")
            onEdited: text => root.action.command = text.trim().split(/\s+/).filter(Boolean)
        }

        RowButton {
            Layout.topMargin: Tokens.spacing.largeIncreased - parent.spacing
            first: true
            last: true
            icon: "delete"
            text: Tr.tr("Delete action")
            onClicked: {
                const index = root.nState.editingItemIndex;
                root.nState.closeSubPage();
                GlobalConfig.launcher.actions.remove(index);
            }
        }
    }
}
