pragma Singleton

import QtQuick
import Quickshell
import Caelestia
import qs.components
import qs.services

Singleton {
    property ShellRoot shellRoot
    // Set by the lock module
    property bool locked

    // Keep the GUI thread's cache warm until the last drawer on any screen closes.
    readonly property bool panelsActive: states.instances.some(s => s.dashboard || s.launcher || s.sidebar)

    function anySidebarOpen(): bool {
        return states.instances.some(s => s.sidebar);
    }

    function forScreen(screen: ShellScreen): ScreenState {
        for (const s of states.instances)
            if (s.modelData === screen)
                return s;
        return null;
    }

    function forActive(): ScreenState {
        const mon = Hypr.focusedMonitor;
        for (const s of states.instances)
            if (Hypr.monitorFor(s.modelData) === mon)
                return s;
        return null;
    }

    function componentsFor(screen: ShellScreen): Components {
        for (const c of components.instances)
            if (c.modelData === screen)
                return c;
        return null;
    }

    // Where a popup opened inside a window goes. In a drawer window that is its interaction wrapper, so hover works
    function popupParentFor(win: QsWindow): Item {
        const drawer = components.instances.find(c => c.rootWindow === win);
        return drawer ? drawer.interactionWrapper : win?.contentItem ?? null; // No window while the item is torn down
    }

    // Panels stay preloaded for a minute after their monitor loses focus, so moving between monitors doesn't rebuild
    // them, but a monitor left alone doesn't keep a hidden copy of every panel
    function releasePreloadSoon(): void {
        preloadRelease.restart();
    }

    function componentsForActive(): Components {
        const mon = Hypr.focusedMonitor;
        for (const c of components.instances)
            if (Hypr.monitorFor(c.modelData) === mon)
                return c;
        return null;
    }

    onPanelsActiveChanged: CUtils.setPanelsActive(panelsActive)

    onLockedChanged: {
        if (!locked)
            CUtils.scheduleTrim(true); // Gives back the lock surfaces' memory
    }

    Variants {
        id: states

        model: Screens.screens

        ScreenState {
            // Not a drawer: daemons/Shortcuts.qml leaves it and preload out of the drawer list by name
            readonly property bool focused: Hypr.monitorFor(modelData) === Hypr.focusedMonitor

            onFocusedChanged: {
                if (focused)
                    preload = true;
                else
                    ShellState.releasePreloadSoon();
            }
            Component.onCompleted: {
                if (focused)
                    preload = true;
            }
        }
    }

    Timer {
        id: preloadRelease

        interval: 60000
        onTriggered: {
            for (const s of states.instances)
                if (!s.focused)
                    s.preload = false;
        }
    }

    Variants {
        id: components

        model: Screens.screens

        Components {}
    }

    component Components: QtObject {
        required property ShellScreen modelData

        property var background
        property var rootWindow
        property var interactionWrapper
        property var bar
        property var panels

        function find(name: string, rootItem: Item): var {
            return CUtils.findChild(rootItem ?? rootWindow?.contentItem, name);
        }

        function findAll(name: string, rootItem: Item): var {
            return CUtils.findChildren(rootItem ?? rootWindow?.contentItem, name);
        }

        function findMatching(pattern: string, rootItem: Item): var {
            return CUtils.findChildrenMatching(rootItem ?? rootWindow?.contentItem, pattern);
        }
    }

    component ComponentRef: QtObject {
        required property ShellScreen screen
        required property string slot
        required property var component

        readonly property QtObject target: ShellState.componentsFor(screen)

        onTargetChanged: {
            if (target)
                target[slot] = component;
        }
        Component.onDestruction: {
            if (target && target[slot] === component)
                target[slot] = null;
        }
    }
}
