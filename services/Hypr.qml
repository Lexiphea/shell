pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Io
import Caelestia.I18n
import Caelestia.Services
import qs.components.misc

Singleton {
    id: root

    readonly property var toplevels: Hyprland.toplevels
    readonly property var workspaces: Hyprland.workspaces
    readonly property var monitors: Hyprland.monitors
    readonly property bool usingLua: Hyprland.usingLua

    readonly property HyprlandToplevel activeToplevel: {
        const t = Hyprland.activeToplevel;
        return t?.workspace?.name.startsWith("special:") || Hyprland.focusedWorkspace?.toplevels.values.length > 0 ? t : null;
    }
    readonly property HyprlandWorkspace focusedWorkspace: Hyprland.focusedWorkspace
    readonly property HyprlandMonitor focusedMonitor: Hyprland.focusedMonitor
    readonly property int activeWsId: focusedWorkspace?.id ?? 1

    readonly property HyprKeyboard keyboard: extras.devices.keyboards.find(kb => kb.main) ?? null
    readonly property bool capsLock: keyboard?.capsLock ?? false
    readonly property bool numLock: keyboard?.numLock ?? false
    readonly property string defaultKbLayout: keyboard?.layout.split(",")[0] ?? "??"
    readonly property string kbLayoutFull: keyboard?.activeKeymap ?? Tr.trCtx("Unknown", "keyboard layout")
    readonly property string kbLayout: kbMap.get(kbLayoutFull) ?? "??"
    property var kbMap: new Map()

    readonly property alias extras: extras
    readonly property alias options: extras.options

    property string lastSpecialWorkspace: ""

    // Lua form of the legacy dispatchers the shell and its default config use
    readonly property var luaDispatchers: ({
            workspace: ws => `hl.dsp.focus({ workspace = "${ws}" })`,
            togglespecialworkspace: name => `hl.dsp.workspace.toggle_special("${name}")`,
            movetoworkspace: args => {
                const [ws, window] = args.split(",");
                return `hl.dsp.window.move({ window = "${window}", workspace = "${ws}", follow = true })`;
            },
            togglefloating: window => `hl.dsp.window.float({ window = "${window}" })`,
            pin: window => `hl.dsp.window.pin({ window = "${window}" })`,
            killwindow: window => `hl.dsp.window.kill({ window = "${window}" })`,
            dpms: state => ({
                        off: `hl.dsp.dpms({ action = "disable" })`,
                        on: `hl.dsp.dpms({ action = "enable" })`
                    })[state]
        })

    signal configReloaded

    // Takes legacy dispatcher syntax and translates it for a Lua config. Anything else is sent as it is
    function dispatch(request: string): void {
        const [, name, args] = request.match(/^(\S+)\s*(.*)$/) ?? [];
        const toLua = usingLua && luaDispatchers[name];
        Hyprland.dispatch(toLua && toLua(args) || request);
    }

    function focusWorkspace(ws: var): void {
        dispatch(`workspace ${ws}`);
    }

    function toggleSpecial(name: string): void {
        dispatch(`togglespecialworkspace ${name}`);
    }

    function setLayerRules(namespace: string, rules: var): void {
        extras.batchMessage(Object.entries(rules).map(([rule, value]) => usingLua ? `eval hl.layer_rule({ match = { namespace = "${namespace}" }, ${rule} = ${value} })` : `keyword layerrule ${rule} ${Number(value)}, match:namespace ${namespace}`));
    }

    function cycleSpecialWorkspace(direction: string): void {
        const openSpecials = workspaces.values.filter(w => w.name.startsWith("special:") && w.lastIpcObject.windows > 0);

        if (openSpecials.length === 0)
            return;

        const activeSpecial = focusedMonitor?.lastIpcObject.specialWorkspace?.name ?? "";

        if (!activeSpecial) {
            if (lastSpecialWorkspace) {
                const workspace = workspaces.values.find(w => w.name === lastSpecialWorkspace);
                if (workspace && workspace.lastIpcObject.windows > 0) {
                    focusWorkspace(lastSpecialWorkspace);
                    return;
                }
            }
            focusWorkspace(openSpecials[0].name);
            return;
        }

        const currentIndex = openSpecials.findIndex(w => w.name === activeSpecial);
        let nextIndex = 0;

        if (currentIndex !== -1) {
            if (direction === "next")
                nextIndex = (currentIndex + 1) % openSpecials.length;
            else
                nextIndex = (currentIndex - 1 + openSpecials.length) % openSpecials.length;
        }

        focusWorkspace(openSpecials[nextIndex].name);
    }

    function monitorFor(screen: ShellScreen): HyprlandMonitor {
        return Hyprland.monitorFor(screen);
    }

    function openSpecialFor(monitor: HyprlandMonitor): HyprlandWorkspace {
        const specialName = monitor?.lastIpcObject.specialWorkspace?.name;
        return specialName ? workspaces.values.find(ws => ws.name === specialName) ?? null : null;
    }

    // The workspace the monitor shows: its open special workspace, else its active one
    function shownWorkspace(monitor: HyprlandMonitor): HyprlandWorkspace {
        return openSpecialFor(monitor) ?? monitor?.activeWorkspace ?? null;
    }

    function hasFullscreen(monitor: HyprlandMonitor): bool {
        return shownWorkspace(monitor)?.toplevels.values.some(t => t.lastIpcObject.fullscreen > 1) ?? false;
    }

    // Whether only floating, non-fullscreen windows sit over the monitor's desktop, counting an open special workspace
    function desktopVisible(monitor: HyprlandMonitor): bool {
        return [monitor?.activeWorkspace, openSpecialFor(monitor)].every(ws => ws?.toplevels.values.every(t => t.lastIpcObject.floating && !t.lastIpcObject.fullscreen) ?? true);
    }

    function trimWsName(name: string): string {
        return name.startsWith("special:") ? name.slice("special:".length) : name;
    }

    function toplevelsForWs(ws: int, ignoredTags = []): list<HyprlandToplevel> {
        return toplevels.values.filter(t => t.workspace && t.workspace.id === ws && !isToplevelIgnored(t, ignoredTags));
    }

    function isToplevelIgnored(toplevel: HyprlandToplevel, ignoredTags = []): bool {
        const ipc = toplevel?.lastIpcObject;
        if (!ipc?.class || !ipc.mapped)
            return true;

        return ipc.tags?.some(tag => ignoredTags.includes(tag.replace(/\*$/, ""))) ?? false;
    }

    function reloadDynamicConfs(): void {
        if (usingLua) {
            extras.batchMessage(['eval hl.bind("Caps_Lock", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })', 'eval hl.bind("Num_Lock", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })', 'eval hl.bind("code:66", hl.dsp.global("caelestia:refreshDevices"), { locked = true, non_consuming = true, ignore_mods = true, release = true })']);
        } else {
            extras.batchMessage(["keyword bindlni ,Caps_Lock,global,caelestia:refreshDevices", "keyword bindlni ,Num_Lock,global,caelestia:refreshDevices", "keyword bindlni ,code:66,global,caelestia:refreshDevices"]);
        }
    }

    onUsingLuaChanged: reloadDynamicConfs()
    Component.onCompleted: reloadDynamicConfs()

    Connections {
        function onRawEvent(event: HyprlandEvent): void {
            const n = event.name;
            if (n.endsWith("v2") || n === "activewindow" || n === "windowtitle")
                return;

            if (n === "configreloaded") {
                root.configReloaded();
                root.reloadDynamicConfs();
            } else if (["workspace", "moveworkspace", "activespecial", "focusedmon"].includes(n)) {
                Hyprland.refreshWorkspaces();
                Hyprland.refreshMonitors();
            } else if (["openwindow", "closewindow", "movewindow"].includes(n)) {
                Hyprland.refreshToplevels();
                Hyprland.refreshWorkspaces();
            } else if (n.includes("mon")) {
                Hyprland.refreshMonitors();
            } else if (n.includes("workspace")) {
                Hyprland.refreshWorkspaces();
            } else if (n.includes("window") || n.includes("group") || ["pin", "fullscreen", "changefloatingmode", "minimize"].includes(n)) {
                Hyprland.refreshToplevels();
            }
        }

        target: Hyprland
    }

    Connections {
        function onLastIpcObjectChanged(): void {
            const specialName = root.focusedMonitor.lastIpcObject.specialWorkspace.name;

            if (specialName && specialName.startsWith("special:")) {
                root.lastSpecialWorkspace = specialName;
            }
        }

        target: root.focusedMonitor
    }

    FileView {
        id: kbLayoutFile

        path: Quickshell.env("CAELESTIA_XKB_RULES_PATH") || "/usr/share/X11/xkb/rules/base.lst"
        onLoaded: {
            const map = new Map();
            const layoutMatch = text().match(/! layout\n([\s\S]*?)\n\n/);
            if (layoutMatch) {
                const lines = layoutMatch[1].split("\n");
                for (const line of lines) {
                    if (!line.trim() || line.trim().startsWith("!"))
                        continue;

                    const match = line.match(/^\s*([a-z]{2,})\s+([a-zA-Z() ]+)$/);
                    if (match)
                        map.set(match[2], match[1]);
                }
            }

            const variantMatch = text().match(/! variant\n([\s\S]*?)\n\n/);
            if (variantMatch) {
                const lines = variantMatch[1].split("\n");
                for (const line of lines) {
                    if (!line.trim() || line.trim().startsWith("!"))
                        continue;

                    const match = line.match(/^\s*([a-zA-Z0-9_-]+)\s+([a-z]{2,}): (.+)$/);
                    if (match)
                        map.set(match[3], match[2]);
                }
            }

            // Reassign so kbLayout re-evaluates, mutating the map does not notify
            root.kbMap = map;
        }
    }

    IpcHandler {
        function refreshDevices(): void {
            extras.refreshDevices();
        }

        function cycleSpecialWorkspace(direction: string): void {
            root.cycleSpecialWorkspace(direction);
        }

        function listSpecialWorkspaces(): string {
            return root.workspaces.values.filter(w => w.name.startsWith("special:") && w.lastIpcObject.windows > 0).map(w => w.name).join("\n");
        }

        target: "hypr"
    }

    // qmllint disable unresolved-type
    CustomShortcut {
        // qmllint enable unresolved-type
        name: "refreshDevices"
        description: "Reload devices"
        onPressed: extras.refreshDevices()
        onReleased: extras.refreshDevices()
    }

    HyprExtras {
        id: extras

        usingLua: Hyprland.usingLua
    }
}
