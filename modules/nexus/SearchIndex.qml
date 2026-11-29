pragma Singleton

import QtQuick
import Caelestia.I18n

// Search destinations for the settings window: every page and the sub-pages that hold settings.
// Keywords are the English labels of the settings on that page; keep them in sync when adding rows.
QtObject {
    id: root

    // Keyed by PageRegistry page id: the page's own keywords, then its sub-pages by their PageCompRegistry
    // name. A sub-page reached through another one names it as its parent.
    readonly property var pages: ({
            wallpaper: {
                keywords: "wallpaper folder display theme dark light mode colours colors transparency opacity base layer layout corner rounding spacing padding panel stretch deform animation screen border frame thickness logo system distribution caelestia focus glow dot matrix dither",
                subs: [
                    {
                        name: "wallpapers",
                        label: Tr.tr("Wallpapers"),
                        icon: "wallpaper",
                        keywords: "browse random change pick image background"
                    },
                    {
                        name: "desktopClock",
                        label: Tr.tr("Desktop clock"),
                        icon: "schedule",
                        keywords: "desktop clock position size scale invert colours colors background blur opacity shadow"
                    },
                    {
                        name: "visualiser",
                        label: Tr.tr("Audio visualiser"),
                        icon: "graphic_eq",
                        keywords: "desktop visualizer bars auto-hide autohide blur rounding spacing"
                    }
                ]
            },
            network: {
                keywords: "wi-fi wifi wireless ethernet wired vpn provider ping interface add network internet",
                subs: [
                    {
                        name: "allNetworks",
                        label: Tr.tr("All networks"),
                        icon: "wifi_find",
                        keywords: "wi-fi wifi scan 2.4 5 ghz secured saved filters"
                    },
                    {
                        name: "savedNetworks",
                        label: Tr.tr("Saved networks"),
                        icon: "bookmark",
                        keywords: "wi-fi wifi known forget remembered"
                    }
                ]
            },
            bluetooth: {
                keywords: "bluetooth pair pairing discoverable pairable devices headphones",
                subs: []
            },
            audio: {
                keywords: "sound output input speakers headphones microphone mute volume devices",
                subs: [
                    {
                        name: "appVolumes",
                        label: Tr.tr("App volumes"),
                        icon: "tune",
                        keywords: "per-app application volume mixer"
                    }
                ]
            },
            panels: {
                keywords: "dashboard taskbar launcher sidebar utilities session menu osd lock screen",
                subs: [
                    {
                        name: "dashboard",
                        label: Tr.tr("Dashboard"),
                        icon: "dashboard",
                        keywords: "tabs media weather performance widgets cpu gpu memory storage network battery clock seconds hover drag threshold animation gif"
                    },
                    {
                        name: "taskbar",
                        label: Tr.tr("Taskbar"),
                        icon: "dock_to_bottom",
                        keywords: "bar persistent hover drag threshold layout entries order spacer logo power button scroll actions volume brightness"
                    },
                    {
                        name: "workspaces",
                        parent: "taskbar",
                        label: Tr.tr("Workspaces"),
                        icon: "workspaces",
                        keywords: "workspace shown active indicator trail occupied unoccupied per monitor windows icons display shapes text labels capitalisation capitalization special scratchpad"
                    },
                    {
                        name: "iconRules",
                        parent: "workspaces",
                        label: Tr.tr("Icon rules"),
                        icon: "interests",
                        keywords: "workspace special window icons rules regex class name match"
                    },
                    {
                        name: "activeWindow",
                        parent: "taskbar",
                        label: Tr.tr("Active window"),
                        icon: "web_asset",
                        keywords: "window title compact inverted hover popout"
                    },
                    {
                        name: "tray",
                        parent: "taskbar",
                        label: Tr.tr("Tray"),
                        icon: "widgets",
                        keywords: "system tray background compact recolour recolor icons popout visible hidden hide replacements substitutions"
                    },
                    {
                        name: "statusIcons",
                        parent: "taskbar",
                        label: Tr.tr("Status icons"),
                        icon: "signal_cellular_alt",
                        keywords: "indicators lock keys caps keyboard layout speakers microphone network bluetooth battery popout"
                    },
                    {
                        name: "clock",
                        parent: "taskbar",
                        label: Tr.tr("Clock"),
                        icon: "schedule",
                        keywords: "time date icon seconds background"
                    },
                    {
                        name: "launcher",
                        label: Tr.tr("Launcher"),
                        icon: "apps",
                        keywords: "app launcher max items shown wallpapers vim keybinds dangerous actions commands search prefix hover drag threshold"
                    },
                    {
                        name: "sidebar",
                        label: Tr.tr("Sidebar"),
                        icon: "dock_to_right",
                        keywords: "hover drag threshold"
                    },
                    {
                        name: "utilities",
                        label: Tr.tr("Utilities"),
                        icon: "construction",
                        keywords: "quick toggles wi-fi wifi bluetooth microphone settings game mode do not disturb dnd vpn cards keep awake idle inhibitor screen recorder"
                    },
                    {
                        name: "session",
                        label: Tr.tr("Session menu"),
                        icon: "power_settings_new",
                        keywords: "power log out logout shut down shutdown poweroff hibernate restart reboot commands icons vim keybinds drag threshold animation gif"
                    },
                    {
                        name: "osd",
                        label: Tr.tr("On-screen display"),
                        icon: "tune",
                        keywords: "osd volume brightness microphone slider hide delay"
                    },
                    {
                        name: "lock",
                        label: Tr.tr("Lock screen"),
                        icon: "lock",
                        keywords: "lockscreen recolour recolor logo notifications power controls fingerprint fprint face howdy visage unlock attempts scan wake password"
                    }
                ]
            },
            apps: {
                keywords: "default applications terminal audio file manager explorer media playback player favourites favorites hidden",
                subs: [
                    {
                        name: "allApps",
                        label: Tr.tr("All apps"),
                        icon: "grid_view",
                        keywords: "installed applications favourite favorite hide hidden"
                    }
                ]
            },
            services: {
                keywords: "polling media refresh system stats wi-fi rescan lyrics backend folder default player names aliases rename volume step brightness step max volume visualiser visualizer bars smart colour color scheme gpu",
                subs: [
                    {
                        name: "notifications",
                        label: Tr.tr("Notifications"),
                        icon: "notifications",
                        keywords: "toasts timeout expire expanded fullscreen group preview click action gestures swipe dismiss drag expand charging game mode do not disturb dnd caps lock num lock keyboard layout vpn now playing"
                    }
                ]
            },
            power: {
                keywords: "idle timeouts lock before sleep suspend hibernate screen off dpms displays stay awake media charging battery warnings low critical level",
                subs: []
            },
            language: {
                keywords: "ui language translation weather location city units temperature celsius fahrenheit kelvin data sizes binary decimal clock format 12-hour 24-hour time date",
                subs: []
            },
            about: {
                keywords: "system information hostname kernel distro firmware device shell cli version credits",
                subs: []
            }
        })

    readonly property list<var> entries: {
        const entries = [];
        PageRegistry.pages.forEach((top, page) => {
            const p = pages[top.id]; // A page without an entry here is still found by its label
            entries.push({
                label: top.label,
                icon: top.icon,
                noFill: top.noFill,
                page,
                subPages: [],
                keywords: p?.keywords ?? ""
            });
            for (const s of p?.subs ?? []) {
                const chain = []; // s and the sub-pages it is reached through, outermost first
                for (let a = s; a; a = p.subs.find(o => o.name === a.parent))
                    chain.unshift(a);
                entries.push({
                    label: s.label,
                    icon: s.icon,
                    path: [top.label, ...chain.slice(0, -1).map(c => c.label)].join(" › "),
                    page,
                    subPages: chain.map(c => c.name),
                    keywords: s.keywords
                });
            }
        });
        return entries;
    }

    // Splits on spaces and punctuation so "wi-fi" and "Panels › Taskbar" match word by word
    function words(text: string): list<string> {
        return text.toLowerCase().split(/[\s\-›&,()\/]+/).filter(Boolean);
    }

    // Every query word must start a word of the entry; label matches rank first
    function search(query: string): list<var> {
        const queryWords = words(query);
        if (!queryWords.length)
            return [];

        const scored = [];
        for (const e of entries) {
            const labelWords = words(e.label);
            const allWords = [...labelWords, ...words(e.path ?? ""), ...words(e.keywords)];
            if (!queryWords.every(q => allWords.some(w => w.startsWith(q))))
                continue;

            const inLabel = queryWords.filter(q => labelWords.some(w => w.startsWith(q))).length;
            scored.push({
                entry: e,
                score: queryWords.length - inLabel
            });
        }

        return scored.sort((a, b) => a.score - b.score).map(s => s.entry);
    }
}
