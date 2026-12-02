pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import Caelestia.Components
import Caelestia.Config
import Caelestia.State
import qs.components.containers
import qs.services

// Monochrome dithered shimmer around the focused window. At rest, four thin corner-overlapping strips around the
// window run a flowing R2-dithered shader without dirtying the window interior. When focus shifts (including across
// monitors or via Hyprland's scrolling layout), a native C++ particle item spawns dots on the exact lit cells of the
// old ring and flows them onto the exact lit cells of the new ring at native refresh rate.
Scope {
    id: scope

    // Global active-window geometry tracked across monitors so dots fly seamlessly across bezels
    readonly property var enabledScreens: Screens.screens.filter(s => GlobalConfig.forScreen(s.name).focusGlow.enabled)
    readonly property bool anyEnabled: enabledScreens.length > 0
    readonly property bool active: anyEnabled && !ShellState.locked && !RuntimeState.gameMode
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

    function reloadLayerRules(): void {
        Hypr.setLayerRules("caelestia-focusglow", {
            no_anim: true,
            blur: false
        });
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

    onAnyEnabledChanged: {
        if (anyEnabled)
            reloadLayerRules();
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
        if (anyEnabled)
            reloadLayerRules();
        if (active) {
            Hypr.extras.refreshActiveWindow();
            updateGlobal();
        }
    }

    Connections {
        function onActiveWindowChanged(): void {
            scope.updateGlobal();
        }

        enabled: scope.active
        target: Hypr.extras
    }

    Connections {
        function onConfigReloaded(): void {
            scope.reloadLayerRules();
        }

        enabled: scope.anyEnabled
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
        running: scope.active && scope.globalAddress !== ""
        repeat: true
        interval: scope.fastPoll ? 33 : 250
        onTriggered: Hypr.extras.refreshActiveWindow()
    }

    Variants {
        model: scope.enabledScreens

        Scope {
            id: root

            required property ShellScreen modelData

            readonly property HyprlandMonitor monitor: Hypr.monitorFor(modelData)
            readonly property bool monitorFullscreen: scope.fullscreenMonitor !== -1 && scope.fullscreenMonitor === monitor?.id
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

            // A show-on-hover bar slides over the window, so the resting ring's left edge follows the bar's live width
            readonly property real barEdge: ShellState.componentsFor(modelData)?.bar?.width ?? 0
            readonly property rect ringRect: gain <= 0 || particles.active || stripRect.x >= barEdge ? stripRect : Qt.rect(barEdge, stripRect.y, Math.max(0, stripRect.x + stripRect.width - barEdge), stripRect.height)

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
                const focused = scope.globalAddress !== "" && scope.globalMonitor === monitor?.id;
                const address = focused ? scope.globalAddress : "";
                const target = focused ? toLocal(scope.globalRect.x, scope.globalRect.y, scope.globalRect.width, scope.globalRect.height) : Qt.rect(0, 0, 0, 0);

                // Retry briefly if scrolling-layout IPC hasn't finished pulling an off-screen window onto the monitor
                if (focused && !isOnScreen(target)) {
                    if (!retryTimer.running)
                        retryTimer.restart();
                    return;
                }

                if (!address) {
                    if (!shown)
                        return;
                    if (nowRect.width > 0 && nowRect.height > 0 && scope.globalAddress && scope.globalMonitor !== monitor?.id && scope.globalRect.width > 0) {
                        const fromRect = scope.copyRect(nowRect);
                        const g = scope.globalRect;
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
                    nowRect = scope.copyRect(target);
                    shown = address;
                    if (scope.prevGlobalAddress && scope.prevGlobalAddress !== address && scope.prevGlobalRect.width > 0) {
                        const p = scope.prevGlobalRect;
                        launch(toLocal(p.x, p.y, p.width, p.height), target, 1, 0.34);
                        return;
                    }
                    pendingScroll = null;
                    particles.clear();
                    glide.stop();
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
                        const reqId = Hypr.extras.queryClient(prevAddr);
                        if (reqId > 0) {
                            pendingScroll = {
                                id: reqId,
                                addr: prevAddr,
                                from: fromRect,
                                to: scope.copyRect(target),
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
                    scope.fastPoll = true;
                    fastPollDecay.restart();
                    const prevRect = scope.copyRect(nowRect);
                    nowRect = scope.copyRect(target);
                    if (particles.active && delta > 8) {
                        particles.startTransition(prevRect, target, -1, Qt.point(0, 0), 0.24);
                    } else if (!particles.active) {
                        glide.to = scope.copyRect(target);
                        glide.restart();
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

            Component.onCompleted: syncFocus()

            // Single Wayland surface and single C++ QQuickItem per monitor (resting 4-strip ring + flying particles
            // share one EGL swapchain with zero QML ShaderEffects, zero per-tick QML bindings, and atomic handoff),
            // still unmapping on fullscreen monitors to preserve direct scanout
            StyledWindow {
                screen: root.modelData
                name: "focusglow"
                visible: scope.active && !root.monitorFullscreen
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
                    stripRect: root.ringRect
                    gain: root.gain

                    onFinished: {
                        if (root.shown) {
                            glide.stop();
                            root.stripRect = scope.copyRect(root.nowRect);
                        } else {
                            root.gain = 0;
                            root.stripRect = Qt.rect(0, 0, 0, 0);
                        }
                    }
                }

                FrameAnimation {
                    running: scope.active && particles.active
                    onTriggered: particles.advance(frameTime)
                }
            }
        }
    }
}
