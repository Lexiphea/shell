pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    // The bar builds a RegExp from these, so only save patterns and flags that compile
    function compiles(pattern: string, flags: string): bool {
        try {
            new RegExp(pattern, flags);
            return true;
        } catch (e) {
            return false;
        }
    }

    // Fields shared by every rule list; nameLabel says what the exact name is matched against
    function ruleFields(nameLabel: string): list<var> {
        return [
            {
                key: "icon",
                label: Tr.tr("Icon"),
                preview: true
            },
            {
                key: "name",
                label: nameLabel,
                icon: "match_case"
            },
            {
                key: "regex",
                label: Tr.tr("Or regex"),
                icon: "regular_expression",
                validate: text => root.compiles(text, ""),
                errorText: Tr.tr("Invalid regex")
            },
            {
                key: "flags",
                label: Tr.tr("Regex flags"),
                icon: "flag",
                validate: text => root.compiles("", text),
                errorText: Tr.tr("Invalid flags")
            }
        ];
    }

    readonly property var newRule: ({
            icon: "",
            name: "",
            regex: "",
            flags: ""
        })

    title: Tr.tr("Icon rules")
    isSubPage: true

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        StyledText {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            Layout.bottomMargin: Tokens.spacing.medium
            text: Tr.tr("Rules are checked from top to bottom and the first match sets the icon. Each rule matches an exact name, or a regex if one is set.")
            color: Colours.palette.m3onSurfaceVariant
            font: Tokens.font.body.small
            wrapMode: Text.WordWrap
        }

        // Workspaces
        SectionHeader {
            text: Tr.tr("Workspaces")
        }

        StyledText {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            Layout.bottomMargin: Tokens.spacing.small
            text: Tr.tr("Used when workspaces are drawn as icons")
            color: Colours.palette.m3outline
            font: Tokens.font.label.small
        }

        ObjectListEditor {
            columns: 2
            list: GlobalConfig.bar.workspaces.workspaceIcons
            fields: root.ruleFields(Tr.tr("Workspace name"))
            newItem: root.newRule
            addLabel: Tr.tr("Add rule")
        }

        // Special workspaces
        SectionHeader {
            text: Tr.tr("Special workspaces")
        }

        ObjectListEditor {
            columns: 2
            list: GlobalConfig.bar.workspaces.specialWorkspaceIcons
            // TRANSLATORS: the name of a special workspace, without the "special:" prefix
            fields: root.ruleFields(Tr.tr("Workspace name"))
            newItem: root.newRule
            addLabel: Tr.tr("Add rule")
        }

        // Windows
        SectionHeader {
            text: Tr.tr("Windows")
        }

        StyledText {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            Layout.bottomMargin: Tokens.spacing.small
            text: Tr.tr("Checked before the app's own category icon")
            color: Colours.palette.m3outline
            font: Tokens.font.label.small
        }

        ObjectListEditor {
            columns: 2
            list: GlobalConfig.bar.workspaces.windowIcons
            fields: root.ruleFields(Tr.tr("Window class"))
            newItem: root.newRule
            addLabel: Tr.tr("Add rule")
        }
    }
}
