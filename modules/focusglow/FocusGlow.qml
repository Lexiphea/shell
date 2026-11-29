pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import Caelestia.Components
import qs.components.containers
import qs.services

// Monochrome dithered shimmer around the focused window. At rest, four thin corner-overlapping strips around the
// window run a flowing R2-dithered shader without dirtying the window interior. When focus shifts (including across
// monitors or via Hyprland's scrolling layout), a native C++ particle item spawns dots on the exact lit cells of the
// old ring and flows them onto the exact lit cells of the new ring at native refresh rate.
Scope {
    id: scope

    // Global active-window geometry tracked across monitors so dots fly seamlessly across bezels
    property string globalAddress: ""
    property rect globalRect: Qt.rect(0, 0, 0, 0)
    property int globalMonitor: -1
    property string prevGlobalAddress: ""
    property rect prevGlobalRect: Qt.rect(0, 0, 0, 0)
    property int globalGen: 0
    property bool fastPoll: false

    readonly property var activeWin: Hypr.extras.activeWindow

    function copyRect(r: rect): rect {
        return Qt.rect(r.x, r.y, r.width, r.height);
    }

    function reloadLayerRules(): void {
        Hypr.setLayerRules("caelestia-focusglow", {
            no_anim: true,
            blur: false
        });
    }

    function updateGlobal(): void {
        const w = activeWin;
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

    Component.onCompleted: {
        reloadLayerRules();
        Hyprland.refreshToplevels();
        Hypr.extras.refreshActiveWindow();
        updateGlobal();
    }

    Connections {
        function onActiveWindowChanged(): void {
            scope.updateGlobal();
        }

        target: Hypr.extras
    }

    Connections {
        function onConfigReloaded(): void {
            scope.reloadLayerRules();
        }

        target: Hypr
    }

    // Hyprland's event socket does not emit resize/colresize events, so poll j/activewindow lightly over the local
    // Unix socket while a non-fullscreen window is active (faster during an active drag/resize)
    Timer {
        id: fastPollDecay

        interval: 450
        onTriggered: scope.fastPoll = false
    }

    Timer {
        running: scope.globalAddress !== ""
        repeat: true
        interval: scope.fastPoll ? 33 : 120
        onTriggered: Hypr.extras.refreshActiveWindow()
    }

    Variants {
        model: Screens.screens

        Scope {
            id: root

            required property ShellScreen modelData

            readonly property HyprlandMonitor monitor: Hypr.monitorFor(modelData)
            readonly property bool monitorFullscreen: !!scope.activeWin?.fullscreen && scope.activeWin.monitor === monitor?.id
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
            property real time: 0
            readonly property bool travelling: particles.active

            function toLocal(x: real, y: real, w: real, h: real): rect {
                if (!monitor || w <= 0 || h <= 0)
                    return Qt.rect(0, 0, 0, 0);
                return Qt.rect(x - monitor.x, y - monitor.y, w, h);
            }

            function findToplevelIpc(addr: string): var {
                if (!addr)
                    return null;
                for (const t of Hypr.toplevels?.values ?? []) {
                    if (t?.lastIpcObject?.address === addr)
                        return t.lastIpcObject;
                }
                return null;
            }

            function rectDelta(a: rect, b: rect): real {
                return Math.abs(a.x - b.x) + Math.abs(a.y - b.y) + Math.abs(a.width - b.width) + Math.abs(a.height - b.height);
            }

            function isOnScreen(r: rect): bool {
                return r.width > 0 && r.height > 0 && r.x + r.width > 0 && r.y + r.height > 0 && r.x < modelData.width && r.y < modelData.height;
            }

            function clip(x: real, y: real, w: real, h: real): rect {
                const l = Math.max(x, 0);
                const t = Math.max(y, 0);
                return Qt.rect(l, t, Math.max(Math.min(x + w, modelData.width) - l, 1), Math.max(Math.min(y + h, modelData.height) - t, 1));
            }

            function fade(to: real): void {
                gainAnim.stop();
                gainAnim.to = to;
                gainAnim.duration = 200;
                gainAnim.restart();
            }

            function launch(fromRect: rect, toRect: rect, toGain: real, dur: real, scrollDelta = Qt.point(0, 0)): void {
                scrollTimer.stop();
                gainAnim.stop();
                gain = toGain;
                particles.startTransition(fromRect, toRect, root.time, scrollDelta, dur);
            }

            function syncFocus(): void {
                const w = scope.activeWin;
                const focused = !!w?.address && w.mapped !== false && w.monitor === monitor?.id && !w.fullscreen;
                const address = focused ? w.address : "";
                const target = focused ? toLocal(w.x, w.y, w.width, w.height) : Qt.rect(0, 0, 0, 0);

                // Retry briefly if scrolling-layout IPC hasn't finished pulling an off-screen window onto the monitor
                if (focused && !isOnScreen(target)) {
                    if (!retryTimer.running)
                        retryTimer.restart();
                    return;
                }

                if (!address) {
                    if (shown && nowRect.width > 0 && nowRect.height > 0 && scope.globalAddress && scope.globalMonitor !== monitor?.id && scope.globalRect.width > 0) {
                        const fromRect = scope.copyRect(nowRect);
                        const g = scope.globalRect;
                        shown = "";
                        launch(fromRect, toLocal(g.x, g.y, g.width, g.height), 0, 0.34);
                        return;
                    }
                    scrollTimer.stop();
                    particles.clear();
                    shown = "";
                    fade(0);
                    return;
                }

                if (!shown || nowRect.width <= 0 || nowRect.height <= 0) {
                    nowRect = scope.copyRect(target);
                    shown = address;
                    if (scope.prevGlobalAddress && scope.prevGlobalAddress !== address && scope.prevGlobalRect.width > 0) {
                        const p = scope.prevGlobalRect;
                        launch(toLocal(p.x, p.y, p.width, p.height), target, 1, 0.34);
                        return;
                    }
                    scrollTimer.stop();
                    particles.clear();
                    stripRect = scope.copyRect(target);
                    fade(1);
                    return;
                }

                if (address !== shown) {
                    const prevAddr = shown;
                    // Copy explicitly: in QML `const fromRect = nowRect` keeps a live property reference
                    const fromRect = scope.copyRect(nowRect);
                    nowRect = scope.copyRect(target);
                    shown = address;

                    // Same screen slot means Hyprland's scrolling layout shifted the strip; grab where prevAddr moved
                    if (rectDelta(fromRect, target) < 40) {
                        gainAnim.stop();
                        gain = 1;
                        pendingScroll = {
                            addr: prevAddr,
                            from: fromRect,
                            to: scope.copyRect(target),
                            ws: w.workspace ?? ""
                        };
                        Hyprland.refreshToplevels();
                        scrollTimer.restart();
                        return;
                    }

                    launch(fromRect, target, 1, 0.34);
                    return;
                }

                // Same window resized or dragged: keep border tightly glued to live geometry
                const delta = rectDelta(nowRect, target);
                if (delta > 0.5) {
                    scope.fastPoll = true;
                    fastPollDecay.restart();
                    const prevRect = scope.copyRect(nowRect);
                    nowRect = scope.copyRect(target);
                    if (particles.active && delta > 8) {
                        particles.startTransition(prevRect, target, root.time, Qt.point(0, 0), 0.24);
                    } else if (!particles.active) {
                        stripRect = scope.copyRect(target);
                    }
                }
            }

            // Driven by scope.globalGen so global/prevGlobalRect are updated before per-monitor syncFocus() runs
            Connections {
                function onGlobalGenChanged(): void {
                    root.syncFocus();
                }

                target: scope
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

            onMonitorChanged: syncFocus()

            Timer {
                id: scrollTimer

                interval: 24
                onTriggered: {
                    const pending = root.pendingScroll;
                    if (!pending)
                        return;
                    const prevIpc = root.findToplevelIpc(pending.addr);
                    let scrollDelta = Qt.point(0, 0);
                    if (prevIpc?.at && prevIpc?.size && prevIpc.monitor === root.monitor?.id && prevIpc.workspace?.name === pending.ws) {
                        const prevNow = root.toLocal(prevIpc.at[0], prevIpc.at[1], prevIpc.size[0], prevIpc.size[1]);
                        scrollDelta = Qt.point(prevNow.x - pending.from.x, prevNow.y - pending.from.y);
                    }
                    particles.startTransition(pending.from, pending.to, root.time, scrollDelta, 0.36);
                }
            }

            Timer {
                id: retryTimer

                interval: 45
                onTriggered: Hypr.extras.refreshActiveWindow()
            }

            // Smooth 60 Hz resting shimmer restricted to the 4 thin strips around the focused window
            Timer {
                running: root.gain > 0 && !root.travelling
                repeat: true
                interval: 16
                onTriggered: root.time += interval / 1000
            }

            NumberAnimation {
                id: gainAnim

                target: root
                property: "gain"
                easing.type: Easing.OutCubic
            }

            Component.onCompleted: syncFocus()

            // Keep surfaces mapped across desktop monitors so swapping monitors never stalls creating/destroying
            // NVIDIA EGL swapchains, while still unmapping on fullscreen monitors to preserve direct scanout
            StyledWindow {
                screen: root.modelData
                name: "focusglow"
                visible: !root.monitorFullscreen
                mask: Region {}
                WlrLayershell.layer: WlrLayer.Top
                WlrLayershell.exclusionMode: ExclusionMode.Ignore

                anchors.top: true
                anchors.left: true
                implicitWidth: root.modelData.width
                implicitHeight: root.modelData.height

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

                    onFinished: {
                        if (root.shown) {
                            root.stripRect = scope.copyRect(root.nowRect);
                            root.time = particles.targetTime;
                        } else {
                            root.gain = 0;
                        }
                    }
                }

                FrameAnimation {
                    running: particles.active
                    onTriggered: particles.advance(frameTime)
                }
            }

            // Four non-overlapping resting strips with inward `corner` overlap so rounded corners are never clipped
            Strip {
                glow: root
                area: root.clip(root.stripRect.x - root.reach, root.stripRect.y - root.reach, root.stripRect.width + root.reach * 2, root.reach + root.corner)
            }
            Strip {
                glow: root
                area: root.clip(root.stripRect.x - root.reach, root.stripRect.y + root.stripRect.height - root.corner, root.stripRect.width + root.reach * 2, root.reach + root.corner)
            }
            Strip {
                glow: root
                area: root.clip(root.stripRect.x - root.reach, root.stripRect.y + root.corner, root.reach + root.corner, Math.max(root.stripRect.height - root.corner * 2, 1))
            }
            Strip {
                glow: root
                area: root.clip(root.stripRect.x + root.stripRect.width - root.corner, root.stripRect.y + root.corner, root.reach + root.corner, Math.max(root.stripRect.height - root.corner * 2, 1))
            }
        }
    }

    component Strip: StyledWindow {
        id: strip

        required property var glow
        required property rect area
        readonly property bool active: !glow.travelling && glow.gain > 0

        screen: glow.modelData
        name: "focusglow"
        visible: !glow.monitorFullscreen
        mask: Region {}
        WlrLayershell.layer: WlrLayer.Top
        WlrLayershell.exclusionMode: ExclusionMode.Ignore

        anchors.top: true
        anchors.left: true
        // qmllint disable unqualified unresolved-type
        margins.top: area.y
        margins.left: area.x
        // qmllint enable unqualified unresolved-type
        implicitWidth: area.width
        implicitHeight: area.height

        ShaderEffect {
            property vector2d origin: Qt.vector2d(strip.area.x, strip.area.y)
            property vector2d size: Qt.vector2d(width, height)
            property real time: strip.active ? strip.glow.time : 0
            property real gain: strip.active ? strip.glow.gain : 0
            property real cell: strip.glow.cell
            property real dotSize: strip.glow.dotSize
            property real corner: strip.glow.corner
            property real falloff: strip.glow.falloff
            property vector4d now: Qt.vector4d(strip.glow.stripRect.x, strip.glow.stripRect.y, strip.glow.stripRect.width, strip.glow.stripRect.height)
            property color ink: strip.glow.ink

            anchors.fill: parent
            opacity: strip.glow.dotOpacity
            fragmentShader: "qrc:/shaders/focusglowring.frag.qsb"
        }
    }
}
