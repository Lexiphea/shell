pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Caelestia.State
import qs.services

// Monochrome dithered shimmer around the focused window. At rest, four thin corner-overlapping strips around the
// window run a flowing R2-dithered shader without dirtying the window interior. When focus shifts (including across
// monitors or via Hyprland's scrolling layout), a native C++ particle item spawns dots on the exact lit cells of the
// old ring and flows them onto the exact lit cells of the new ring at native refresh rate.
//
// This singleton tracks the focused window across monitors; each drawers window draws its monitor's part with a
// FocusGlowLayer, so the glow needs no surface, render thread or GPU context of its own.
Singleton {
    id: scope

    // Global active-window geometry tracked across monitors so dots fly seamlessly across bezels
    readonly property var enabledScreens: Screens.screens.filter(s => GlobalConfig.forScreen(s.name).focusGlow.enabled)
    readonly property bool anyEnabled: enabledScreens.length > 0
    readonly property bool active: anyEnabled && !ShellState.locked && !RuntimeState.gameMode
    readonly property bool idle: idleMonitor.isIdle
    property string globalAddress: ""
    property rect globalRect: Qt.rect(0, 0, 0, 0)
    property int globalMonitor: -1
    property int fullscreenMonitor: -1
    property string prevGlobalAddress: ""
    property rect prevGlobalRect: Qt.rect(0, 0, 0, 0)
    property int globalGen: 0
    property bool fastPoll: false

    function copyRect(r: rect): rect {
        return Qt.rect(r.x, r.y, r.width, r.height);
    }

    // Polls faster for a moment, while the focused window is being resized or dragged
    function pollFast(): void {
        fastPoll = true;
        fastPollDecay.restart();
    }

    function updateGlobal(): void {
        const w = Hypr.extras.activeWindow;
        fullscreenMonitor = w?.fullscreen ? (w.monitor ?? -1) : -1;
        if (!w?.address || w.mapped === false || w.fullscreen) {
            prevGlobalAddress = "";
            prevGlobalRect = Qt.rect(0, 0, 0, 0);
            globalAddress = "";
            globalRect = Qt.rect(0, 0, 0, 0);
            globalMonitor = -1;
            globalGen++;
            return;
        }
        const nextRect = Qt.rect(w.x, w.y, w.width, w.height);
        if (w.address !== globalAddress) {
            prevGlobalAddress = globalAddress;
            prevGlobalRect = copyRect(globalRect);
            globalAddress = w.address;
            globalMonitor = w.monitor;
        }
        globalRect = nextRect;
        globalGen++;
    }

    onActiveChanged: {
        if (active) {
            Hypr.extras.refreshActiveWindow();
            updateGlobal();
        } else {
            fastPoll = false;
            fastPollDecay.stop();
        }
    }

    Component.onCompleted: {
        if (active) {
            Hypr.extras.refreshActiveWindow();
            updateGlobal();
        }
    }

    // A stationary window can still be receiving keyboard or pointer input.
    IdleMonitor {
        id: idleMonitor

        enabled: scope.active
        timeout: 3
        respectInhibitors: false
    }

    Connections {
        function onActiveWindowChanged(): void {
            scope.updateGlobal();
        }

        enabled: scope.active
        target: Hypr.extras
    }

    // Hyprland's event socket does not emit resize/colresize events, so poll j/activewindow lightly over the local
    // Unix socket while a non-fullscreen window is active (faster during an active drag/resize)
    Timer {
        id: fastPollDecay

        interval: 450
        onTriggered: scope.fastPoll = false
    }

    Timer {
        running: scope.active && scope.globalAddress !== ""
        repeat: true
        interval: scope.fastPoll ? 33 : 250
        onTriggered: Hypr.extras.refreshActiveWindow()
    }
}
