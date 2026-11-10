pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.controls
import qs.services

// IPv4 settings of a saved NetworkManager connection: the assignment method,
// the fields that method needs and an Apply button that shows up on changes.
ColumnLayout {
    id: root

    required property string connectionName

    property string method: "auto" // "auto" | "auto-dns" | "manual"
    property var saved: null // Config as last loaded or applied, null until loaded
    property bool saving

    readonly property bool loaded: saved !== null
    readonly property bool showDns: method === "manual" || method === "auto-dns"
    readonly property var edited: ({
            method: method,
            address: addressField.text.trim(),
            gateway: gatewayField.text.trim(),
            dns: dnsField.text.trim()
        })
    readonly property bool hasChanges: loaded && (method !== saved.method || (method === "manual" && (edited.address !== saved.address || edited.gateway !== saved.gateway)) || (showDns && edited.dns !== saved.dns))

    signal configLoaded(cfg: var)

    function load(): void {
        if (!root.connectionName)
            return;
        Nmcli.getIpv4Config(root.connectionName, cfg => {
            if (!cfg)
                return;
            root.method = cfg.method;
            methodSelect.active = cfg.method === "manual" ? manualItem : (cfg.method === "auto-dns" ? autoDnsItem : autoItem);
            addressField.text = cfg.address;
            gatewayField.text = cfg.gateway;
            dnsField.text = cfg.dns;
            root.saved = cfg;
            root.configLoaded(cfg);
        });
    }

    function save(): void {
        if (!root.connectionName)
            return;

        // Flag the offending field before touching nmcli
        const fields = root.method === "manual" ? [addressField, gatewayField, dnsField] : root.showDns ? [dnsField] : [];
        const invalid = fields.find(f => !f.valid);
        if (invalid) {
            invalid.isError = true;
            return;
        }

        const cfg = root.edited;
        root.saving = true;
        Nmcli.setIpv4Config(root.connectionName, cfg, result => {
            root.saving = false;
            if (result?.success)
                root.saved = cfg;
            else if (cfg.method === "manual")
                addressField.isError = true;
            else
                dnsField.isError = true;
        });
    }

    Layout.fillWidth: true
    spacing: Tokens.spacing.extraSmall / 2

    Component.onCompleted: load()

    SectionHeader {
        text: Tr.tr("IPv4")
    }

    SelectRow {
        id: methodSelect

        first: true
        last: root.method === "auto"
        label: Tr.tr("IP assignment")
        // TRANSLATORS: DHCP and DNS are protocol names, leave them untranslated
        fallbackText: Tr.tr("Automatic (DHCP)")
        fallbackIcon: "lan"

        onSelected: item => root.method = item === manualItem ? "manual" : (item === autoDnsItem ? "auto-dns" : "auto")

        menuItems: [
            MenuItem {
                id: autoItem

                icon: "lan"
                text: Tr.tr("Automatic (DHCP)")
            },
            MenuItem {
                id: autoDnsItem

                icon: "dns"
                text: Tr.tr("Automatic, DNS only")
            },
            MenuItem {
                id: manualItem

                icon: "edit"
                text: Tr.trCtx("Manual", "ip configuration method")
            }
        ]

        Behavior on bottomLeftRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on bottomRightRadius {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // Address + gateway: manual only. DNS: manual and DNS-only.
    Collapsible {
        Layout.topMargin: root.showDns ? Tokens.spacing.large : -root.spacing
        shown: root.showDns
        contentHeight: dnsColumn.implicitHeight

        Behavior on Layout.topMargin {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        ColumnLayout {
            id: dnsColumn

            anchors.left: parent.left
            anchors.right: parent.right
            spacing: root.method === "manual" ? Tokens.spacing.large : 0

            Behavior on spacing {
                Anim {
                    type: Anim.DefaultEffects
                }
            }

            Collapsible {
                shown: root.method === "manual"
                contentHeight: manualColumn.implicitHeight

                ColumnLayout {
                    id: manualColumn

                    anchors.left: parent.left
                    anchors.right: parent.right
                    spacing: Tokens.spacing.large

                    StyledTextField {
                        id: addressField

                        Layout.fillWidth: true
                        // TRANSLATORS: CIDR is a networking term, leave it untranslated
                        placeholderText: Tr.tr("Address (CIDR)")
                        leadingIcon: "router"
                        supportingText: Tr.tr("IP and prefix, e.g. 192.168.1.50/24")
                        errorText: Tr.tr("Enter a valid address in CIDR notation")
                        inputMethodHints: Qt.ImhNoPredictiveText
                        validate: /^(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)\/(?:3[0-2]|[12]?\d)$/
                    }

                    StyledTextField {
                        id: gatewayField

                        Layout.fillWidth: true
                        placeholderText: Tr.tr("Gateway")
                        leadingIcon: "exit_to_app"
                        errorText: Tr.tr("Enter a valid gateway address")
                        inputMethodHints: Qt.ImhNoPredictiveText
                        validate: /^$|^(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)$/
                    }
                }
            }

            StyledTextField {
                id: dnsField

                Layout.fillWidth: true
                placeholderText: Tr.tr("DNS servers")
                leadingIcon: "dns"
                // TRANSLATORS: describes the DNS servers field above: several addresses separated by commas
                supportingText: Tr.tr("Comma-separated")
                errorText: Tr.tr("Enter valid DNS server addresses")
                inputMethodHints: Qt.ImhNoPredictiveText
                validate: /^$|^\s*(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d)(?:\s*,\s*(?:(?:25[0-5]|2[0-4]\d|1?\d?\d)\.){3}(?:25[0-5]|2[0-4]\d|1?\d?\d))*\s*$/
            }
        }
    }

    // Swaps to a loading spinner while applying
    Collapsible {
        Layout.fillWidth: false
        Layout.alignment: Qt.AlignRight
        implicitWidth: applyBtn.implicitWidth
        shown: root.hasChanges || root.saving
        contentHeight: applyBtn.implicitHeight

        ButtonBase {
            id: applyBtn

            shapeMorph: true
            isRound: true
            inactiveColour: Colours.palette.m3primary
            inactiveOnColour: Colours.palette.m3onPrimary
            stateLayer.disabled: root.saving

            implicitWidth: applyMetrics.width + Tokens.padding.extraLarge * 2
            implicitHeight: applyMetrics.height + Tokens.padding.medium * 2

            onClicked: {
                if (!root.saving)
                    root.save();
            }

            TextMetrics {
                id: applyMetrics

                text: Tr.tr("Apply")
                font: applyBtn.font
            }

            AnimLoader {
                anchors.centerIn: parent
                sourceComp: root.saving ? applyLoadingComp : applyTextComp
                outAnimType: Anim.SlowEffects
                inAnimType: Anim.SlowEffects
            }

            Component {
                id: applyLoadingComp

                LoadingIndicator {
                    implicitSize: Math.round(Tokens.font.body.medium.pointSize * 1.4)
                    color: applyBtn.onColour
                }
            }

            Component {
                id: applyTextComp

                StyledText {
                    text: applyMetrics.text
                    font: applyBtn.font
                    color: applyBtn.onColour
                }
            }
        }
    }

    // Animates between zero height and its content's height
    component Collapsible: Item {
        required property bool shown
        required property real contentHeight

        Layout.fillWidth: true
        implicitHeight: shown ? contentHeight : 0
        opacity: shown ? 1 : 0
        visible: opacity > 0 // Hidden fields must not take clicks or focus

        Behavior on implicitHeight {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }
}
