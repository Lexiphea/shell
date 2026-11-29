pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import Caelestia.Components
import qs.components.containers
import qs.services

// Monochrome dithered shimmer around the focused window. At rest, four thin corner-overlapping strips around the
// window run a flowing R2-dithered shader without dirtying the window interior. When focus shifts (or Hyprland's
// scrolling layout slides windows), a native C++ particle item spawns dots on the exact lit cells of the old ring
// and flows them via coherent curl physics onto the exact lit cells of the new ring at native refresh rate.
Scope {
    id: scope

    function reloadLayerRules(): void {
        Hypr.setLayerRules("caelestia-focusglow", {
            no_anim: true,
            blur: false
        });
    }

    Component.onCompleted: {
        reloadLayerRules();
        Hyprland.refreshToplevels();
        Hypr.extras.refreshActiveWindow();
    }

    // Hyprland's event socket does not emit resize/colresize events, so poll j/activewindow lightly over the local
    // Unix socket (fast while a resize/drag is happening, relaxed when idle) to keep the border glued to window edges
    property bool fastPoll: false

    Timer {
        id: fastPollDecay

        interval: 450
        onTriggered: scope.fastPoll = false
    }

    Timer {
        running: true
        repeat: true
        interval: scope.fastPoll ? 33 : 120
        onTriggered: Hypr.extras.refreshActiveWindow()
    }

    Connections {
        function onConfigReloaded(): void {
            scope.reloadLayerRules();
        }

        target: Hypr
    }

    Variants {
        model: Screens.screens

        Scope {
            id: root

            required property ShellScreen modelData

            readonly property HyprlandMonitor monitor: Hypr.monitorFor(modelData)
            readonly property var activeWin: Hypr.extras.activeWindow
            readonly property string activeKey: activeWin?.address && monitor ? `${monitor.id}:${monitor.x},${monitor.y}:${activeWin.address}:${activeWin.monitor}:${activeWin.fullscreen}:${activeWin.x},${activeWin.y},${activeWin.width},${activeWin.height}` : ""
            readonly property color ink: "#eeeae2"
            readonly property real dotOpacity: 0.95
            readonly property real cell: 2.0
            readonly property real dotSize: 1.0
            readonly property real corner: 4.0
            readonly property real falloff: 3.8
            readonly property int reach: 15

            property string shown: ""
            property rect nowRect: Qt.rect(0, 0, 0, 0)
            // Resting strips stay pinned to stripRect and only move to nowRect once particles finish landing,
            // preventing the strips from flashing onto the new window before the flight starts
            property rect stripRect: Qt.rect(0, 0, 0, 0)
            property string pendingScrollAddr: ""
            property rect pendingScrollFrom: Qt.rect(0, 0, 0, 0)
            property rect pendingScrollTo: Qt.rect(0, 0, 0, 0)
            property string pendingScrollWs: ""
            property real gain: 0
            property real time: 0
            readonly property bool travelling: particles.active

            function copyRect(r: rect): rect {
                return Qt.rect(r.x, r.y, r.width, r.height);
            }

            function rectForWin(w: var): rect {
                if (!w?.address || !monitor)
                    return Qt.rect(0, 0, 0, 0);
                return Qt.rect(w.x - monitor.x, w.y - monitor.y, w.width, w.height);
            }

            function rectForIpc(ipc: var): rect {
                if (!ipc?.at || !ipc?.size || !monitor)
                    return Qt.rect(0, 0, 0, 0);
                return Qt.rect(ipc.at[0] - monitor.x, ipc.at[1] - monitor.y, ipc.size[0], ipc.size[1]);
            }

            function findToplevelIpc(addr: string): var {
                if (!addr)
                    return null;
                const list = Hypr.toplevels?.values ?? [];
                for (let i = 0; i < list.length; ++i) {
                    const obj = list[i]?.lastIpcObject;
                    if (obj?.address === addr)
                        return obj;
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
                const r = Math.min(x + w, modelData.width);
                const b = Math.min(y + h, modelData.height);
                return Qt.rect(l, t, Math.max(r - l, 1), Math.max(b - t, 1));
            }

            function fade(to: real): void {
                gainAnim.stop();
                gainAnim.to = to;
                gainAnim.duration = 200;
                gainAnim.restart();
            }

            function syncFocus(): void {
                const w = activeWin;
                const focused = !!w?.address && w.mapped !== false && w.monitor === monitor?.id && !w.fullscreen;
                const address = focused ? w.address : "";
                const target = focused ? rectForWin(w) : Qt.rect(0, 0, 0, 0);

                // If scrolling layout IPC hasn't finished pulling an off-screen window onto the monitor yet, retry briefly
                if (focused && !isOnScreen(target)) {
                    if (!retryTimer.running)
                        retryTimer.restart();
                    return;
                }

                if (!address) {
                    scrollTimer.stop();
                    particles.clear();
                    shown = "";
                    fade(0);
                    return;
                }

                if (!shown || nowRect.width <= 0 || nowRect.height <= 0) {
                    scrollTimer.stop();
                    particles.clear();
                    nowRect = copyRect(target);
                    stripRect = copyRect(target);
                    shown = address;
                    fade(1);
                    return;
                }

                if (address !== shown) {
                    const prevAddr = shown;
                    // Explicit value copy: in QML `const fromRect = nowRect` keeps a live property reference
                    const fromRect = copyRect(nowRect);
                    const toRect = copyRect(target);
                    nowRect = copyRect(toRect);
                    shown = address;
                    gainAnim.stop();
                    gain = 1;

                    // If the new window landed in the exact same screen slot (Hyprland scrolling layout shifted the
                    // strip), wait one brief tick for Hyprland.refreshToplevels() to report where prevAddr scrolled to
                    if (rectDelta(fromRect, toRect) < 40) {
                        pendingScrollAddr = prevAddr;
                        pendingScrollFrom = copyRect(fromRect);
                        pendingScrollTo = copyRect(toRect);
                        pendingScrollWs = w.workspace ?? "";
                        Hyprland.refreshToplevels();
                        scrollTimer.restart();
                        return;
                    }

                    scrollTimer.stop();
                    particles.startTransition(fromRect, toRect, root.time, Qt.point(0, 0), 0.34);
                    return;
                }

                // Same window resized or dragged: keep border tightly glued to the live window geometry
                const delta = rectDelta(nowRect, target);
                if (delta > 0.5) {
                    scope.fastPoll = true;
                    fastPollDecay.restart();
                    const prevRect = copyRect(nowRect);
                    const toRect = copyRect(target);
                    nowRect = copyRect(toRect);
                    if (particles.active && delta > 8) {
                        particles.startTransition(prevRect, toRect, root.time, Qt.point(0, 0), 0.24);
                    } else if (!particles.active) {
                        stripRect = copyRect(toRect);
                    }
                }
            }

            onActiveKeyChanged: syncFocus()
            onMonitorChanged: syncFocus()

            Timer {
                id: scrollTimer

                interval: 24
                onTriggered: {
                    const prevIpc = root.findToplevelIpc(root.pendingScrollAddr);
                    let scrollDelta = Qt.point(0, 0);
                    if (prevIpc && prevIpc.monitor === root.monitor?.id && prevIpc.workspace?.name === root.pendingScrollWs) {
                        const prevNow = root.rectForIpc(prevIpc);
                        scrollDelta = Qt.point(prevNow.x - root.pendingScrollFrom.x, prevNow.y - root.pendingScrollFrom.y);
                    }
                    particles.startTransition(root.pendingScrollFrom, root.pendingScrollTo, root.time, scrollDelta, 0.36);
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

            // Full-screen particle overlay: completely idle (0 vertices, 0 repaints) at rest, native refresh rate in flight
            StyledWindow {
                screen: root.modelData
                name: "focusglow"
                visible: root.gain > 0 || root.travelling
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
                        // Move resting strips to the destination and resume at the exact pixel-matched targetTime
                        root.stripRect = root.copyRect(root.nowRect);
                        root.time = particles.targetTime;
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
        visible: glow.gain > 0 || glow.travelling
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
