pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components.controls
import qs.modules.nexus.common

PageBase {
    id: root

    component ActionRow: ConnectedRect {
        id: actionRow

        // Key into session.icons and session.commands
        required property string action

        Layout.fillWidth: true
        implicitHeight: actionLayout.implicitHeight + Tokens.padding.medium * 2

        RowLayout {
            id: actionLayout

            anchors.fill: parent
            anchors.margins: Tokens.padding.medium
            anchors.leftMargin: Tokens.padding.largeIncreased
            anchors.rightMargin: Tokens.padding.largeIncreased
            spacing: Tokens.spacing.small

            StyledTextField {
                Layout.preferredWidth: parent.width * 0.35
                placeholderText: Tr.tr("Icon")
                leadingIcon: text
                text: GlobalConfig.session.icons[actionRow.action]
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onEditingFinished: {
                    if (text && text !== GlobalConfig.session.icons[actionRow.action])
                        GlobalConfig.session.icons[actionRow.action] = text;
                }
            }

            StyledTextField {
                Layout.fillWidth: true
                placeholderText: Tr.tr("Command")
                text: GlobalConfig.session.commands[actionRow.action].join(" ")
                inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                onEditingFinished: {
                    const command = text.trim().split(/\s+/).filter(Boolean);
                    if (command.length && command.join(" ") !== GlobalConfig.session.commands[actionRow.action].join(" "))
                        GlobalConfig.session.commands[actionRow.action] = command;
                }
            }
        }
    }

    title: Tr.tr("Session menu")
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
            checked: Config.session.enabled
            onToggled: GlobalConfig.session.enabled = checked
        }

        ToggleRow {
            text: Tr.tr("Vim keybinds")
            subtext: Tr.tr("Move between buttons with Ctrl+J/K or Ctrl+N/P")
            checked: Config.session.vimKeybinds
            onToggled: GlobalConfig.session.vimKeybinds = checked
        }

        StepperRow {
            label: Tr.tr("Drag threshold")
            subtext: Tr.tr("Pixels dragged before the session menu opens")
            value: Config.session.dragThreshold
            from: 0
            to: 200
            stepSize: 5
            onMoved: v => GlobalConfig.session.dragThreshold = v
        }

        TextFieldRow {
            last: true
            label: Tr.tr("Animation")
            icon: "gif_box"
            supportingText: Tr.tr("GIF shown in the menu; leave empty to hide it")
            value: GlobalConfig.paths.sessionGif
            onEdited: text => GlobalConfig.paths.sessionGif = text.trim()
        }

        // Buttons, in the order they appear in the menu
        SectionHeader {
            text: Tr.tr("Log out")
        }

        ActionRow {
            first: true
            last: true
            action: "logout"
        }

        SectionHeader {
            text: Tr.tr("Shut down")
        }

        ActionRow {
            first: true
            last: true
            action: "shutdown"
        }

        SectionHeader {
            text: Tr.tr("Hibernate")
        }

        ActionRow {
            first: true
            last: true
            action: "hibernate"
        }

        SectionHeader {
            text: Tr.tr("Restart")
        }

        ActionRow {
            first: true
            last: true
            action: "reboot"
        }
    }
}
