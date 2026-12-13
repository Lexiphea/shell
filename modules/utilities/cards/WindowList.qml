pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell.Hyprland
import Quickshell.Widgets
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.containers
import qs.components.controls
import qs.services
import qs.utils

// Every open window, on any workspace, to pick one to record
ColumnLayout {
    id: root

    signal picked(address: string)
    signal cancelled

    function wsOrder(toplevel: HyprlandToplevel): int {
        const ws = toplevel.workspace;
        return ws.name.startsWith("special:") ? 1e9 : ws.id;
    }

    spacing: 0

    RowLayout {
        spacing: Tokens.spacing.medium

        MaterialIcon {
            Layout.alignment: Qt.AlignVCenter
            text: "select_window"
            fontStyle: Tokens.font.icon.large
        }

        StyledText {
            Layout.alignment: Qt.AlignVCenter
            Layout.fillWidth: true
            text: Tr.tr("Pick a window to record")
            font: Tokens.font.body.medium
        }

        IconButton {
            icon: "close"
            type: IconButton.Text
            onClicked: root.cancelled()
        }
    }

    StyledListView {
        id: list

        model: Hypr.toplevels.values.filter(t => t.workspace).sort((a, b) => root.wsOrder(a) - root.wsOrder(b))

        Layout.fillWidth: true
        Layout.rightMargin: -Tokens.spacing.small
        implicitHeight: Math.min(contentHeight, (Tokens.font.body.large.pointSize + Tokens.padding.small * 3) * 8)
        clip: true

        StyledScrollBar.vertical: StyledScrollBar {
            flickable: list
        }

        delegate: Item {
            id: win

            required property HyprlandToplevel modelData

            anchors.left: list.contentItem.left
            anchors.right: list.contentItem.right
            anchors.rightMargin: Tokens.spacing.small
            implicitHeight: row.implicitHeight + Tokens.padding.small * 2

            StateLayer {
                radius: Tokens.rounding.small
                onClicked: root.picked(`0x${win.modelData.address}`)
            }

            RowLayout {
                id: row

                anchors.fill: parent
                anchors.margins: Tokens.padding.small
                spacing: Tokens.spacing.medium

                IconImage {
                    implicitSize: title.implicitHeight
                    source: Icons.getAppIcon(win.modelData.lastIpcObject.class ?? "", "image-missing")
                }

                StyledText {
                    id: title

                    Layout.fillWidth: true
                    text: win.modelData.title
                    elide: Text.ElideRight
                }

                StyledText {
                    text: Hypr.trimWsName(win.modelData.workspace.name)
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.body.small
                }
            }
        }
    }
}
