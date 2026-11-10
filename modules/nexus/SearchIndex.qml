pragma Singleton

import QtQuick
import Caelestia.I18n

// Search destinations for the settings window. Each entry opens a page (index into PageRegistry.pages)
// and then the given sub-pages (indices into that page's StackPage in PageCompRegistry).
// Keywords are the English labels of the settings on that page; keep them in sync when adding rows.
QtObject {
    id: root

    // One element per PageRegistry page, in the same order: the page's own keywords, then its sub-pages.
    // A sub-page's path defaults to the page label.
    readonly property list<var> pages: [
        {
            // Wallpaper & style
            keywords: "wallpaper folder display theme dark light mode colours colors transparency opacity base layer layout corner rounding spacing padding panel stretch deform animation screen border frame thickness logo system distribution caelestia",
            subs: [
                {
                    label: Tr.tr("Wallpapers"),
                    icon: "wallpaper",
                    subPages: [1],
                    keywords: "browse random change pick image background"
                },
                {
                    label: Tr.tr("Desktop clock"),
                    icon: "schedule",
                    subPages: [3],
                    keywords: "desktop clock position size scale invert colours colors background blur opacity shadow"
                },
                {
                    label: Tr.tr("Audio visualiser"),
                    icon: "graphic_eq",
                    subPages: [4],
                    keywords: "desktop visualizer bars auto-hide autohide blur rounding spacing"
                }
            ]
        },
        {
            // Network
            keywords: "wi-fi wifi wireless ethernet wired vpn provider ping interface add network internet",
            subs: [
                {
                    label: Tr.tr("All networks"),
                    icon: "wifi_find",
                    subPages: [5],
                    keywords: "wi-fi wifi scan 2.4 5 ghz secured saved filters"
                },
                {
                    label: Tr.tr("Saved networks"),
                    icon: "bookmark",
                    subPages: [6],
                    keywords: "wi-fi wifi known forget remembered"
                }
            ]
        },
        {
            // Connected devices
            keywords: "bluetooth pair pairing discoverable pairable devices headphones",
            subs: []
        },
        {
            // Audio
            keywords: "sound output input speakers headphones microphone mute volume devices",
            subs: [
                {
                    label: Tr.tr("App volumes"),
                    icon: "tune",
                    subPages: [1],
                    keywords: "per-app application volume mixer"
                }
            ]
        },
        {
            // Panels
            keywords: "dashboard taskbar launcher sidebar utilities session menu osd lock screen",
            subs: [
                {
                    label: Tr.tr("Dashboard"),
                    icon: "dashboard",
                    subPages: [1],
                    keywords: "tabs media weather performance widgets cpu gpu memory storage network battery clock seconds hover drag threshold animation gif"
                },
                {
                    label: Tr.tr("Taskbar"),
                    icon: "dock_to_bottom",
                    subPages: [2],
                    keywords: "bar persistent hover drag threshold layout entries order spacer logo power button scroll actions volume brightness"
                },
                {
                    label: Tr.tr("Workspaces"),
                    path: Tr.tr("Panels › Taskbar"),
                    icon: "workspaces",
                    subPages: [2, 6],
                    keywords: "workspace shown active indicator trail occupied unoccupied per monitor windows icons display shapes text labels capitalisation capitalization special scratchpad"
                },
                {
                    label: Tr.tr("Icon rules"),
                    path: Tr.tr("Panels › Taskbar › Workspaces"),
                    icon: "interests",
                    subPages: [2, 6, 14],
                    keywords: "workspace special window icons rules regex class name match"
                },
                {
                    label: Tr.tr("Active window"),
                    path: Tr.tr("Panels › Taskbar"),
                    icon: "web_asset",
                    subPages: [2, 7],
                    keywords: "window title compact inverted hover popout"
                },
                {
                    label: Tr.tr("Tray"),
                    path: Tr.tr("Panels › Taskbar"),
                    icon: "widgets",
                    subPages: [2, 8],
                    keywords: "system tray background compact recolour recolor icons popout visible hidden hide replacements substitutions"
                },
                {
                    label: Tr.tr("Status icons"),
                    path: Tr.tr("Panels › Taskbar"),
                    icon: "signal_cellular_alt",
                    subPages: [2, 9],
                    keywords: "indicators lock keys caps keyboard layout speakers microphone network bluetooth battery popout"
                },
                {
                    label: Tr.tr("Clock"),
                    path: Tr.tr("Panels › Taskbar"),
                    icon: "schedule",
                    subPages: [2, 10],
                    keywords: "time date icon seconds background"
                },
                {
                    label: Tr.tr("Launcher"),
                    icon: "apps",
                    subPages: [3],
                    keywords: "app launcher max items shown wallpapers vim keybinds dangerous actions commands search prefix hover drag threshold"
                },
                {
                    label: Tr.tr("Sidebar"),
                    icon: "dock_to_right",
                    subPages: [4],
                    keywords: "hover drag threshold"
                },
                {
                    label: Tr.tr("Utilities"),
                    icon: "construction",
                    subPages: [5],
                    keywords: "quick toggles wi-fi wifi bluetooth microphone settings game mode do not disturb dnd vpn cards keep awake idle inhibitor screen recorder"
                },
                {
                    label: Tr.tr("Session menu"),
                    icon: "power_settings_new",
                    subPages: [11],
                    keywords: "power log out logout shut down shutdown poweroff hibernate restart reboot commands icons vim keybinds drag threshold animation gif"
                },
                {
                    label: Tr.tr("On-screen display"),
                    icon: "tune",
                    subPages: [12],
                    keywords: "osd volume brightness microphone slider hide delay"
                },
                {
                    label: Tr.tr("Lock screen"),
                    icon: "lock",
                    subPages: [13],
                    keywords: "lockscreen recolour recolor logo notifications power controls fingerprint fprint face howdy unlock attempts scan wake password"
                }
            ]
        },
        {
            // Apps
            keywords: "default applications terminal audio file manager explorer media playback player favourites favorites hidden",
            subs: [
                {
                    label: Tr.tr("All apps"),
                    icon: "grid_view",
                    subPages: [1],
                    keywords: "installed applications favourite favorite hide hidden"
                }
            ]
        },
        {
            // Services
            keywords: "polling media refresh system stats wi-fi rescan lyrics backend folder default player names aliases rename volume step brightness step max volume visualiser visualizer bars smart colour color scheme gpu",
            subs: [
                {
                    label: Tr.tr("Notifications"),
                    icon: "notifications",
                    subPages: [1],
                    keywords: "toasts timeout expire expanded fullscreen group preview click action gestures swipe dismiss drag expand charging game mode do not disturb dnd caps lock num lock keyboard layout vpn now playing"
                }
            ]
        },
        {
            // Power
            keywords: "idle timeouts lock before sleep suspend hibernate screen off dpms displays stay awake media charging battery warnings low critical level",
            subs: []
        },
        {
            // Language & region
            keywords: "ui language translation weather location city units temperature celsius fahrenheit kelvin data sizes binary decimal clock format 12-hour 24-hour time date",
            subs: []
        },
        {
            // About
            keywords: "system information hostname kernel distro firmware device shell cli version credits",
            subs: []
        }
    ]

    readonly property list<var> entries: {
        const entries = [];
        pages.forEach((p, page) => {
            const top = PageRegistry.pages[page];
            entries.push({
                label: top.label,
                icon: top.icon,
                page,
                subPages: [],
                keywords: p.keywords
            });
            for (const s of p.subs)
                entries.push(Object.assign({
                    path: top.label,
                    page
                }, s));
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
