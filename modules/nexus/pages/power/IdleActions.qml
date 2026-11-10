pragma Singleton

import QtQuick
import Caelestia.I18n
import qs.components.controls

// Idle timeout actions. The daemon treats "lock" and Hyprland dispatchers (strings) and commands
// (lists, tried as session actions first) differently, so each kind keeps its own value type.
QtObject {
    id: root

    readonly property list<MenuItem> items: [
        MenuItem {
            text: Tr.trCtx("Nothing", "idle action")
            value: "none"
        },
        MenuItem {
            text: Tr.trCtx("Lock screen", "idle action")
            value: "lock"
        },
        MenuItem {
            text: Tr.trCtx("Turn off displays", "idle action")
            value: "dpms"
        },
        MenuItem {
            text: Tr.trCtx("Suspend", "idle action")
            value: "suspend"
        },
        MenuItem {
            text: Tr.trCtx("Hibernate", "idle action")
            value: "hibernate"
        },
        MenuItem {
            text: Tr.trCtx("Suspend then hibernate", "idle action")
            value: "suspendThenHibernate"
        },
        MenuItem {
            text: Tr.trCtx("Hyprland dispatcher", "idle action")
            value: "dispatch"
        },
        MenuItem {
            text: Tr.trCtx("Run command", "idle action")
            value: "command"
        }
    ]

    readonly property var icons: ({
            none: "block",
            lock: "lock",
            dpms: "desktop_access_disabled",
            suspend: "bedtime",
            hibernate: "downloading",
            suspendThenHibernate: "bedtime",
            dispatch: "terminal",
            command: "terminal"
        })

    // The config only accepts a string or a QStringList, and plain JS arrays arrive as neither,
    // so lists are passed through this typed property first
    property list<string> listBuffer

    function stringList(items: var): var {
        listBuffer = items;
        return listBuffer;
    }

    // Value written for a built-in kind
    function preset(kind: string): var {
        if (kind === "none")
            return "";
        if (kind === "lock")
            return "lock";
        if (kind === "dpms")
            return "dpms off";
        return stringList([kind]);
    }

    function kindOf(action: var): string {
        if (!action || action.length === 0)
            return "none";
        if (typeof action === "string")
            return action === "lock" ? "lock" : action === "dpms off" ? "dpms" : "dispatch";
        if (action.length === 1 && ["suspend", "hibernate", "suspendThenHibernate"].includes(action[0]))
            return action[0];
        return "command";
    }

    function item(kind: string): MenuItem {
        return items.find(i => i.value === kind);
    }

    function toText(action: var): string {
        return typeof action === "string" ? action : Array.from(action ?? []).join(" ");
    }

    // Empty text clears the action
    function fromText(kind: string, text: string): var {
        const t = text.trim();
        return kind === "dispatch" || !t ? t : stringList(t.split(/\s+/));
    }

    function label(action: var): string {
        const kind = kindOf(action);
        return kind === "dispatch" || kind === "command" ? toText(action) : item(kind).text;
    }

    function duration(seconds: int): string {
        const m = Math.floor(seconds / 60);
        const s = seconds % 60;
        if (m === 0)
            return Tr.tr("%1 s").arg(s);
        return s === 0 ? Tr.tr("%1 min").arg(m) : Tr.tr("%1 min %2 s").arg(m).arg(s);
    }
}
