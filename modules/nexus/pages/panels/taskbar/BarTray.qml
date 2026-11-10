pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell.Services.SystemTray
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.nexus.common

PageBase {
    id: root

    // Unique ids of running tray apps and of hidden apps, so hidden ones can be shown again while not running
    readonly property list<string> trayIds: [...new Set([...SystemTray.items.values.map(i => i.id), ...GlobalConfig.bar.tray.hiddenIcons])]

    title: Tr.tr("Tray")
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
            text: Tr.trCtx("Background", "taskbar tray: draw a background behind the tray")
            checked: Config.bar.tray.background
            onToggled: GlobalConfig.bar.tray.background = checked
        }

        ToggleRow {
            // TRANSLATORS: tint system tray icons with the theme accent colour
            text: Tr.tr("Recolour icons")
            checked: Config.bar.tray.recolour
            onToggled: GlobalConfig.bar.tray.recolour = checked
        }

        ToggleRow {
            text: Tr.trCtx("Compact", "taskbar tray layout")
            checked: Config.bar.tray.compact
            onToggled: GlobalConfig.bar.tray.compact = checked
        }

        ToggleRow {
            last: true
            text: Tr.tr("Popout on hover")
            subtext: Tr.tr("Show the tray menu popout when hovering")
            checked: Config.bar.popouts.tray
            onToggled: GlobalConfig.bar.popouts.tray = checked
        }

        // Visible icons: apps in the tray now, plus hidden ones that aren't running so they can be unhidden
        SectionHeader {
            text: Tr.tr("Visible icons")
        }

        StyledText {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.small
            visible: root.trayIds.length === 0
            text: Tr.tr("No apps are in the tray right now")
            color: Colours.palette.m3onSurfaceVariant
            font: Tokens.font.body.small
        }

        Repeater {
            model: root.trayIds

            ToggleRow {
                required property string modelData
                required property int index

                readonly property SystemTrayItem trayItem: SystemTray.items.values.find(i => i.id === modelData) ?? null

                first: index === 0
                last: index === root.trayIds.length - 1
                text: trayItem?.title || modelData
                subtext: trayItem ? (trayItem.title && trayItem.title !== modelData ? modelData : "") : Tr.tr("Not running")
                checked: !GlobalConfig.bar.tray.hiddenIcons.includes(modelData)
                onToggled: {
                    const hidden = GlobalConfig.bar.tray.hiddenIcons.filter(id => id !== modelData);
                    GlobalConfig.bar.tray.hiddenIcons = checked ? hidden : [...hidden, modelData];
                }
            }
        }

        // Icon replacements
        SectionHeader {
            text: Tr.tr("Icon replacements")
        }

        ObjectListEditor {
            list: GlobalConfig.bar.tray.iconSubs
            // TRANSLATORS: id is the identifier a tray app reports, shown under its name in Visible icons
            fields: [
                {
                    key: "id",
                    label: Tr.tr("Tray app id"),
                    icon: "widgets"
                },
                {
                    key: "icon",
                    label: Tr.tr("Icon name"),
                    icon: "image"
                },
                {
                    key: "image",
                    label: Tr.tr("Or image path"),
                    icon: "folder"
                }
            ]
            newItem: ({
                    id: "",
                    icon: "",
                    image: ""
                })
            addLabel: Tr.tr("Replace an icon")
        }
    }
}
