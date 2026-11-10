pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Components
import Caelestia.Config
import Caelestia.I18n
import qs.components.misc
import qs.services
import qs.utils
import qs.modules.nexus.common

// Detail / settings sub-page for the active Wi-Fi network. Reached by tapping
// the active network row (settings icon) on NetworkPage.
PageBase {
    id: root

    readonly property Ref nmcliRef: Ref {
        service: Nmcli
    }

    readonly property string ssid: nState.selectedNetworkSsid
    readonly property var ap: Nmcli.findNetwork(root.ssid)
    readonly property var details: Nmcli.wirelessDeviceDetails
    readonly property bool isActive: !!Nmcli.active && Nmcli.active.ssid === root.ssid

    property bool autoconnect: true

    // Close if the network is no longer active (e.g. disconnected elsewhere).
    // ...But not when the page was opened from saved networks
    onApChanged: {
        if (!nState.networkDetailsFromSaved && ipv4.loaded && !root.ap)
            nState.closeSubPage();
    }

    title: root.ssid || Tr.tr("Network")
    isSubPage: true

    Component.onCompleted: {
        Nmcli.getWirelessDeviceDetails();
    }

    ColumnLayout {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        width: root.cappedWidth
        spacing: Tokens.spacing.extraSmall / 2

        // ---- Action buttons --------------------------------------------------
        ButtonRow {
            Layout.bottomMargin: Tokens.spacing.large - parent.spacing
            Layout.alignment: Qt.AlignHCenter
            Layout.minimumWidth: Math.round(root.cappedWidth * (root.isActive ? 0.7 : 0.5))
            spacing: Tokens.spacing.small

            ActionButton {
                shapeMorph: root.isActive
                inactiveColour: Colours.palette.m3errorContainer
                inactiveOnColour: Colours.palette.m3onErrorContainer
                icon: "delete"
                text: Tr.tr("Forget")

                onClicked: {
                    Nmcli.forgetNetwork(root.ssid);
                    root.nState.closeSubPage();
                }
            }

            ActionButton {
                visible: root.isActive
                inactiveColour: Colours.palette.m3primaryContainer
                inactiveOnColour: Colours.palette.m3onPrimaryContainer
                icon: "link_off"
                text: Tr.tr("Disconnect")

                onClicked: {
                    Nmcli.disconnectFromNetwork();
                    root.nState.closeSubPage();
                }
            }
        }

        // ---- Connection info (only shows when active) ---------------------------------
        SectionHeader {
            first: true
            text: Tr.tr("Connection")
            visible: root.isActive
        }

        InfoRow {
            first: true
            icon: "signal_wifi_4_bar"
            label: Tr.tr("Signal")
            value: root.ap ? Strings.percent(root.ap.strength) : "—"
            visible: root.isActive
        }

        InfoRow {
            icon: "lock"
            label: Tr.tr("Security")
            value: root.ap?.security || Tr.trCtx("Open", "wifi security type")
            visible: root.isActive
        }

        InfoRow {
            icon: "graphic_eq"
            label: Tr.tr("Frequency")
            // TRANSLATORS: %1 = channel frequency; MHz is a unit, leave it untranslated
            value: root.ap && root.ap.frequency > 0 ? Tr.tr("%1 MHz").arg(root.ap.frequency) : "—"
            visible: root.isActive
        }

        InfoRow {
            icon: "lan"
            label: Tr.tr("IP address")
            value: root.details?.ipAddress || "—"
            visible: root.isActive
        }

        InfoRow {
            icon: "router"
            label: Tr.tr("Gateway")
            value: root.details?.gateway || "—"
            visible: root.isActive
        }

        InfoRow {
            last: true
            icon: "memory"
            label: Tr.tr("MAC address")
            value: root.details?.macAddress || "—"
            visible: root.isActive
        }

        // ---- Behaviour -------------------------------------------------------
        SectionHeader {
            first: !root.isActive
            text: Tr.tr("Behaviour")
        }

        ToggleRow {
            first: true
            last: true
            text: Tr.tr("Connect automatically")
            subtext: Tr.tr("Join this network when it's in range")
            checked: root.autoconnect
            enabled: ipv4.loaded
            onToggled: {
                root.autoconnect = checked;
                Nmcli.setAutoconnect(root.ssid, checked);
            }
        }

        Ipv4Form {
            id: ipv4

            connectionName: root.ssid
            onConfigLoaded: cfg => root.autoconnect = cfg.autoconnect
        }
    }
}
