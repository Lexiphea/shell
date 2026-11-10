pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

// Edits general.battery.warnLevels[nState.editingItemIndex]
PageBase {
    id: root

    readonly property var warning: GlobalConfig.general.battery.warnLevels.at(root.nState.editingItemIndex)

    title: Tr.tr("Battery warning")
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

        StepperRow {
            first: true
            label: Tr.tr("Warn at")
            subtext: Tr.tr("Battery percentage that shows this warning")
            value: root.warning?.level ?? 0
            from: 1
            to: 100
            stepSize: 1
            onMoved: v => root.warning.level = Math.round(v)
        }

        ToggleRow {
            last: true
            text: Tr.tr("Critical")
            subtext: Tr.tr("Show the warning as an error")
            checked: root.warning?.critical ?? false
            onToggled: root.warning.critical = checked
        }

        SectionHeader {
            text: Tr.tr("Message")
        }

        TextFieldRow {
            first: true
            label: Tr.tr("Title")
            icon: "title"
            value: root.warning?.title ?? ""
            onEdited: text => root.warning.title = text
        }

        TextFieldRow {
            label: Tr.tr("Message")
            icon: "notes"
            value: root.warning?.message ?? ""
            onEdited: text => root.warning.message = text
        }

        TextFieldRow {
            last: true
            label: Tr.tr("Icon")
            icon: root.warning?.icon || "battery_android_alert"
            supportingText: Tr.tr("Material Symbols icon name")
            value: root.warning?.icon ?? ""
            onEdited: text => root.warning.icon = text.trim()
        }

        RowButton {
            Layout.topMargin: Tokens.spacing.largeIncreased - parent.spacing
            first: true
            last: true
            icon: "delete"
            text: Tr.tr("Delete warning")
            onClicked: {
                const index = root.nState.editingItemIndex;
                root.nState.closeSubPage();
                GlobalConfig.general.battery.warnLevels.remove(index);
            }
        }
    }
}
