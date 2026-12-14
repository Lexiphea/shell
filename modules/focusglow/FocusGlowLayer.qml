pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Caelestia.Components
import qs.services
import qs.modules.focusglow

// One monitor's part of the focus glow, drawn at the bottom of that monitor's drawers window so it shares its surface.
// FocusGlow tracks the focused window; this follows it on this monitor, flying dots in from and out to other monitors
Item {
    id: root

    required property ShellScreen modelData

    readonly property HyprlandMonitor monitor: Hypr.monitorFor(modelData)
    readonly property bool monitorFullscreen: FocusGlow.fullscreenMonitor !== -1 && FocusGlow.fullscreenMonitor === monitor?.id
    readonly property color ink: "#eeeae2"
    readonly property real dotOpacity: 0.95
    readonly property real cell: 2.0
    readonly property real dotSize: 1.0
    readonly property real corner: 4.0
    readonly property real falloff: 3.8
    readonly property int reach: 15

    property string shown: ""
    property rect nowRect: Qt.rect(0, 0, 0, 0)
    // Resting strips stay pinned to stripRect until particles finish landing so they never flash early
    property rect stripRect: Qt.rect(0, 0, 0, 0)
    property var pendingScroll: null
    property real gain: 0

    function toLocal(x: real, y: real, w: real, h: real): rect {
        if (!monitor || w <= 0 || h <= 0)
            return Qt.rect(0, 0, 0, 0);
        return Qt.rect(x - monitor.x, y - monitor.y, w, h);
    }

    function rectDelta(a: rect, b: rect): real {
        return Math.abs(a.x - b.x) + Math.abs(a.y - b.y) + Math.abs(a.width - b.width) + Math.abs(a.height - b.height);
    }

    function isOnScreen(r: rect): bool {
        return r.width > 0 && r.height > 0 && r.x + r.width > 0 && r.y + r.height > 0 && r.x < modelData.width && r.y < modelData.height;
    }

    function fade(to: real): void {
        if (Math.abs(gain - to) < 0.001) {
            gainAnim.stop();
            gain = to;
            return;
        }
        gainAnim.stop();
        gainAnim.to = to;
        gainAnim.duration = 200;
        gainAnim.restart();
    }

    function launch(fromRect: rect, toRect: rect, toGain: real, dur: real): void {
        pendingScroll = null;
        gainAnim.stop();
        gain = toGain;
        particles.startTransition(fromRect, toRect, -1, Qt.point(0, 0), dur);
    }

    function syncFocus(): void {
        const focused = FocusGlow.globalAddress !== "" && FocusGlow.globalMonitor === monitor?.id;
        const address = focused ? FocusGlow.globalAddress : "";
        const target = focused ? toLocal(FocusGlow.globalRect.x, FocusGlow.globalRect.y, FocusGlow.globalRect.width, FocusGlow.globalRect.height) : Qt.rect(0, 0, 0, 0);

        // Retry briefly if scrolling-layout IPC hasn't finished pulling an off-screen window onto the monitor
        if (focused && !isOnScreen(target)) {
            if (!retryTimer.running)
                retryTimer.restart();
            return;
        }

        if (!address) {
            if (!shown)
                return;
            if (nowRect.width > 0 && nowRect.height > 0 && FocusGlow.globalAddress && FocusGlow.globalMonitor !== monitor?.id && FocusGlow.globalRect.width > 0) {
                const fromRect = FocusGlow.copyRect(nowRect);
                const g = FocusGlow.globalRect;
                shown = "";
                stripRect = Qt.rect(0, 0, 0, 0);
                launch(fromRect, toLocal(g.x, g.y, g.width, g.height), 0, 0.34);
                return;
            }
            pendingScroll = null;
            particles.clear();
            shown = "";
            fade(0);
            return;
        }

        if (!shown || nowRect.width <= 0 || nowRect.height <= 0) {
            nowRect = FocusGlow.copyRect(target);
            shown = address;
            if (FocusGlow.prevGlobalAddress && FocusGlow.prevGlobalAddress !== address && FocusGlow.prevGlobalRect.width > 0) {
                const p = FocusGlow.prevGlobalRect;
                launch(toLocal(p.x, p.y, p.width, p.height), target, 1, 0.34);
                return;
            }
            pendingScroll = null;
            particles.clear();
            glide.stop();
            stripRect = FocusGlow.copyRect(target);
            fade(1);
            return;
        }

        if (address !== shown) {
            const prevAddr = shown;
            // Copy explicitly: in QML `const fromRect = nowRect` keeps a live property reference
            const fromRect = FocusGlow.copyRect(nowRect);
            nowRect = FocusGlow.copyRect(target);
            shown = address;

            // Same screen slot means Hyprland's scrolling layout shifted the strip; grab where prevAddr moved
            if (rectDelta(fromRect, target) < 40) {
                gainAnim.stop();
                gain = 1;
                const reqId = Hypr.extras.queryClient(prevAddr);
                if (reqId > 0) {
                    pendingScroll = {
                        id: reqId,
                        addr: prevAddr,
                        from: fromRect,
                        to: FocusGlow.copyRect(target),
                        ws: Hypr.extras.activeWindow?.workspace ?? ""
                    };
                } else {
                    particles.startTransition(fromRect, target, -1, Qt.point(0, 0), 0.36);
                }
                return;
            }

            launch(fromRect, target, 1, 0.34);
            return;
        }

        // Same window resized or dragged: keep border tightly glued to live geometry
        const delta = rectDelta(nowRect, target);
        if (delta > 0.5) {
            FocusGlow.pollFast();
            const prevRect = FocusGlow.copyRect(nowRect);
            nowRect = FocusGlow.copyRect(target);
            if (particles.active && delta > 8) {
                particles.startTransition(prevRect, target, -1, Qt.point(0, 0), 0.24);
            } else if (!particles.active) {
                glide.to = FocusGlow.copyRect(target);
                glide.restart();
            }
        }
    }

    anchors.fill: parent
    // Hidden on a fullscreen monitor, so the drawers window draws nothing over a fullscreen window
    visible: FocusGlow.active && !monitorFullscreen

    onMonitorChanged: syncFocus()
    Component.onCompleted: syncFocus()

    // Driven by FocusGlow.globalGen so global/prevGlobalRect are updated before per-monitor syncFocus() runs
    Connections {
        function onGlobalGenChanged(): void {
            root.syncFocus();
        }

        target: FocusGlow
    }

    Connections {
        function onIdChanged(): void {
            root.syncFocus();
        }

        function onXChanged(): void {
            root.syncFocus();
        }

        function onYChanged(): void {
            root.syncFocus();
        }

        target: root.monitor
    }

    Connections {
        function onClientQueried(requestId: int, win: var): void {
            const pending = root.pendingScroll;
            if (!pending || pending.id !== requestId)
                return;
            root.pendingScroll = null;
            let scrollDelta = Qt.point(0, 0);
            if (win.address === pending.addr && win.width > 0 && win.height > 0 && win.monitor === root.monitor?.id && win.workspace === pending.ws) {
                const prevNow = root.toLocal(win.x, win.y, win.width, win.height);
                scrollDelta = Qt.point(prevNow.x - pending.from.x, prevNow.y - pending.from.y);
            }
            particles.startTransition(pending.from, pending.to, -1, scrollDelta, 0.36);
        }

        enabled: root.pendingScroll !== null
        target: Hypr.extras
    }

    Timer {
        id: retryTimer

        interval: 45
        onTriggered: Hypr.extras.refreshActiveWindow()
    }

    // Hyprland has no resize event, so geometry arrives in polled steps; gliding over one fast-poll interval
    // turns the steps into continuous motion while a window is resized or dragged
    PropertyAnimation {
        id: glide

        target: root
        property: "stripRect"
        duration: 40
    }

    NumberAnimation {
        id: gainAnim

        target: root
        property: "gain"
        easing.type: Easing.OutCubic
    }

    // A single C++ QQuickItem draws the resting 4-strip ring and the flying particles, with no QML ShaderEffects, no
    // per-tick QML bindings and an atomic handoff between the two
    FocusGlowParticles {
        id: particles

        anchors.fill: parent
        opacity: root.dotOpacity
        ink: root.ink
        cell: root.cell
        dotSize: root.dotSize
        corner: root.corner
        falloff: root.falloff
        reach: root.reach
        stripRect: root.stripRect
        gain: root.gain
        shimmerPaused: FocusGlow.idle

        onFinished: {
            if (root.shown) {
                glide.stop();
                root.stripRect = FocusGlow.copyRect(root.nowRect);
            } else {
                root.gain = 0;
                root.stripRect = Qt.rect(0, 0, 0, 0);
            }
        }
    }

    FrameAnimation {
        running: FocusGlow.active && particles.active
        onTriggered: particles.advance(frameTime)
    }
}
