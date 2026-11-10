pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common

// Edits general.idle.timeouts[nState.editingItemIndex]
PageBase {
    id: root

    readonly property var timeout: GlobalConfig.general.idle.timeouts.at(root.nState.editingItemIndex)
    // Kept separately so a custom kind can be picked before its text is entered
    property string kind: IdleActions.kindOf(timeout?.idleAction)
    readonly property bool custom: kind === "dispatch" || kind === "command"

    title: Tr.tr("Idle timeout")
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
            checked: root.timeout?.enabled ?? true
            onToggled: root.timeout.enabled = checked
        }

        StepperRow {
            label: Tr.tr("Timeout")
            subtext: Tr.tr("Seconds of inactivity before the action runs")
            value: root.timeout?.timeout ?? 0
            from: 5
            to: 86400
            stepSize: 30
            onMoved: v => root.timeout.timeout = Math.round(v)
        }

        SelectRow {
            last: !root.custom
            label: Tr.tr("Action")
            menuItems: IdleActions.items
            active: IdleActions.item(root.kind)
            onSelected: item => {
                root.kind = item.value;
                if (root.custom)
                    return;
                root.timeout.idleAction = IdleActions.preset(item.value);
                root.timeout.returnAction = item.value === "dpms" ? "dpms on" : "";
            }
        }

        TextFieldRow {
            visible: root.custom
            label: root.kind === "dispatch" ? Tr.tr("Dispatcher") : Tr.tr("Command")
            icon: "terminal"
            supportingText: root.kind === "dispatch" ? Tr.tr("e.g. dpms off") : ""
            value: root.kind === IdleActions.kindOf(root.timeout?.idleAction) ? IdleActions.toText(root.timeout.idleAction) : ""
            onEdited: text => root.timeout.idleAction = IdleActions.fromText(root.kind, text)
        }

        TextFieldRow {
            visible: root.custom
            last: true
            label: Tr.tr("When active again")
            icon: "undo"
            supportingText: Tr.tr("Runs when you return; leave empty to do nothing")
            value: IdleActions.toText(root.timeout?.returnAction)
            onEdited: text => root.timeout.returnAction = IdleActions.fromText(root.kind, text)
        }

        // Conditions
        SectionHeader {
            text: Tr.tr("Conditions")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Wait while media plays")
            checked: root.timeout?.inhibitWhenAudio ?? false
            onToggled: root.timeout.inhibitWhenAudio = checked
        }

        ToggleRow {
            text: Tr.tr("Wait while charging")
            checked: root.timeout?.inhibitWhenCharging ?? false
            onToggled: root.timeout.inhibitWhenCharging = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Respect inhibitors")
            subtext: Tr.tr("Wait while an app asks to keep the screen on")
            checked: root.timeout?.respectInhibitors ?? true
            onToggled: root.timeout.respectInhibitors = checked
        }

        RowButton {
            Layout.topMargin: Tokens.spacing.largeIncreased - parent.spacing
            first: true
            last: true
            icon: "delete"
            text: Tr.tr("Delete timeout")
            onClicked: {
                const index = root.nState.editingItemIndex;
                root.nState.closeSubPage();
                GlobalConfig.general.idle.timeouts.remove(index);
            }
        }
    }
}
