pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.utils
import qs.modules.nexus.common

PageBase {
    id: root

    required property int index // Into launcher.actions
    readonly property var action: GlobalConfig.launcher.actions.at(index)

    title: Tr.tr("Launcher action")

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
            value: Tr.trMarked(root.action?.name ?? "")
            onEdited: text => root.action.name = text.trim()
        }

        TextFieldRow {
            label: Tr.tr("Description")
            icon: "notes"
            value: Tr.trMarked(root.action?.description ?? "")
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
            value: Exec.toText(root.action?.command)
            onEdited: text => root.action.command = Exec.fromText(text)
        }

        RowButton {
            Layout.topMargin: Tokens.spacing.largeIncreased - parent.spacing
            first: true
            last: true
            icon: "delete"
            text: Tr.tr("Delete action")
            onClicked: {
                root.nState.closeSubPage();
                GlobalConfig.launcher.actions.remove(root.index);
            }
        }
    }
}
