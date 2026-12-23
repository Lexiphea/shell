pragma Singleton

import QtQuick
import qs.services

// Connecting to a Wi-Fi network from a list: the steps the settings window and the bar popout share
QtObject {
    id: root

    // onPasswordNeeded(network) is called when a secured network has no saved profile
    function handleConnect(network, onPasswordNeeded): void {
        if (!network) {
            return;
        }

        if (Nmcli.active && Nmcli.active.ssid !== network.ssid) {
            Nmcli.disconnectFromNetwork();
            Qt.callLater(() => {
                root.connectToNetwork(network, onPasswordNeeded);
            });
        } else {
            root.connectToNetwork(network, onPasswordNeeded);
        }
    }

    function connectToNetwork(network, onPasswordNeeded): void {
        if (!network) {
            return;
        }

        if (network.isSecure && !Nmcli.hasSavedProfile(network.ssid)) {
            Nmcli.connectToNetwork(network.ssid, "", network.bssid, result => {
                if (result.needsPassword) {
                    Nmcli.clearPendingConnection();
                    onPasswordNeeded?.(network);
                }
            });
        } else {
            Nmcli.connectToNetwork(network.ssid, "", network.bssid, null);
        }
    }

    function connectWithPassword(network, password, onResult): void {
        if (!network) {
            return;
        }

        Nmcli.connectToNetwork(network.ssid, password || "", network.bssid || "", onResult || null);
    }
}
