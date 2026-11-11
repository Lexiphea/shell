pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.modules.nexus.common
import qs.modules.nexus.pages.power

PageBase {
    id: root

    title: Tr.tr("Power")

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // Idle
        SectionHeader {
            first: true
            text: Tr.tr("Idle")
        }

        ToggleRow {
            first: true
            text: Tr.tr("Lock before sleep")
            subtext: Tr.tr("Lock the screen when the system suspends")
            checked: GlobalConfig.general.idle.lockBeforeSleep
            onToggled: GlobalConfig.general.idle.lockBeforeSleep = checked
        }

        ToggleRow {
            text: Tr.tr("Stay awake while media plays")
            subtext: Tr.tr("Pause every timeout while something is playing")
            checked: GlobalConfig.general.idle.inhibitWhenAudio
            onToggled: GlobalConfig.general.idle.inhibitWhenAudio = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Stay awake while charging")
            subtext: Tr.tr("Pause every timeout while plugged in")
            checked: GlobalConfig.general.idle.inhibitWhenCharging
            onToggled: GlobalConfig.general.idle.inhibitWhenCharging = checked
        }

        // Timeouts
        SectionHeader {
            text: Tr.tr("Timeouts")
        }

        Repeater {
            model: GlobalConfig.general.idle.timeouts.values

            NavRow {
                required property var modelData
                required property int index

                first: index === 0
                icon: IdleActions.icons[IdleActions.kindOf(modelData.idleAction)]
                // TRANSLATORS: %1 is a duration, e.g. 3 min
                text: Tr.tr("After %1").arg(IdleActions.duration(modelData.timeout))
                subtext: (modelData.enabled ?? true) ? IdleActions.label(modelData.idleAction) : Tr.tr("Off")
                onClicked: root.nState.openSubPage("idleTimeout", {
                    index
                })
            }
        }

        RowButton {
            first: GlobalConfig.general.idle.timeouts.values.length === 0
            last: true
            icon: "add"
            text: Tr.tr("Add timeout")
            onClicked: {
                GlobalConfig.general.idle.timeouts.insert({
                    timeout: 300,
                    idleAction: "lock"
                });
                root.nState.openSubPage("idleTimeout", {
                    index: GlobalConfig.general.idle.timeouts.values.length - 1
                });
            }
        }

        // Battery
        SectionHeader {
            text: Tr.tr("Battery")
        }

        StepperRow {
            first: true
            last: true
            label: Tr.tr("Hibernate at")
            subtext: Tr.tr("Battery percentage that hibernates the system")
            value: GlobalConfig.general.battery.criticalLevel
            to: 50
            onMoved: v => GlobalConfig.general.battery.criticalLevel = Math.round(v)
        }

        SectionHeader {
            text: Tr.tr("Battery warnings")
        }

        Repeater {
            model: GlobalConfig.general.battery.warnLevels.values

            NavRow {
                required property var modelData
                required property int index

                first: index === 0
                icon: modelData.icon || "battery_android_alert"
                text: modelData.title ? Tr.trMarked(modelData.title) : Tr.tr("Battery warning")
                // TRANSLATORS: %1 is a battery percentage
                subtext: Tr.tr("At %1%").arg(modelData.level)
                onClicked: root.nState.openSubPage("batteryWarning", {
                    index
                })
            }
        }

        RowButton {
            first: GlobalConfig.general.battery.warnLevels.values.length === 0
            last: true
            icon: "add"
            text: Tr.tr("Add warning")
            onClicked: {
                GlobalConfig.general.battery.warnLevels.insert({
                    level: 15,
                    title: Tr.mark("Low battery"),
                    icon: "battery_android_alert"
                });
                root.nState.openSubPage("batteryWarning", {
                    index: GlobalConfig.general.battery.warnLevels.values.length - 1
                });
            }
        }
    }
}
