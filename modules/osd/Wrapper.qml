pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import qs.components
import qs.components.containers
import qs.services

Item {
    id: root

    required property ShellScreen screen
    required property ScreenState screenState
    required property bool sidebarOrSessionVisible

    property bool hovered
    property bool allowSeparateSurface
    property bool singleChange
    readonly property Brightness.Monitor monitor: Brightness.getMonitorForScreen(root.screen)
    readonly property bool shouldBeActive: screenState.osd && Config.osd.enabled && !(screenState.utilities && Config.utilities.enabled)
    property real offsetScale: shouldBeActive ? 0 : 1
    property real sidebarOffset: sidebarOrSessionVisible ? 12 : 0

    function show(): void {
        // One step usually finishes animating as the drawer opens. Only pay for a
        // second render context if another step arrives while the OSD is up.
        singleChange = !screenState.osd;
        screenState.osd = true;
        timer.restart();
    }

    onShouldBeActiveChanged: {
        if (!shouldBeActive)
            singleChange = false;
    }

    onVisibleChanged: {
        if (!visible)
            controls.presented = false;
    }

    visible: offsetScale < 1
    anchors.rightMargin: (-implicitWidth - 5 - sidebarOffset) * offsetScale
    implicitWidth: content.implicitWidth
    implicitHeight: content.implicitHeight
    opacity: 1 - offsetScale

    Behavior on offsetScale {
        Anim {}
    }

    Connections {
        function onMutedChanged(): void {
            root.show();
        }

        function onVolumeChanged(): void {
            root.show();
        }

        function onSourceMutedChanged(): void {
            root.show();
        }

        function onSourceVolumeChanged(): void {
            root.show();
        }

        target: Audio
    }

    Connections {
        function onBrightnessChanged(): void {
            root.show();
        }

        target: root.monitor
    }

    Timer {
        id: timer

        interval: root.Config.osd.hideDelay
        onTriggered: {
            if (!root.hovered)
                root.screenState.osd = false;
        }
    }

    // Keep the background in the drawer. Only the moving controls need a new frame.
    // Let pointer events reach Interactions, which restores the controls here on hover.
    StyledWindow {
        id: controls

        readonly property bool requested: {
            if (root.singleChange || !root.allowSeparateSurface || root.hovered || root.sidebarOrSessionVisible)
                return false;
            if (!root.shouldBeActive || root.offsetScale !== 0 || content.status !== Loader.Ready)
                return false;
            return root.width > 0 && root.height > 0 && root.height <= root.screen.height;
        }
        property bool presented

        name: "osd"
        screen: root.screen
        visible: requested || (presented && root.visible && !ShellState.locked)
        implicitWidth: content.implicitWidth
        implicitHeight: content.implicitHeight
        anchors.top: true
        anchors.right: true
        // Match the drawer's integer position when the height is odd.
        margins.top: Math.floor((root.screen.height - implicitHeight) / 2) // qmllint disable unqualified unresolved-type
        WlrLayershell.exclusionMode: ExclusionMode.Ignore
        WlrLayershell.layer: WlrLayer.Top
        mask: Region {}

        // Keep the outgoing surface painted until the drawer has drawn the controls.
        Loader {
            active: controls.presented && !controls.requested
            sourceComponent: content.sourceComponent
        }

        // A new layer window is visible before Wayland configures its first frame.
        Connections {
            function onFrameSwapped(): void {
                controls.presented = controls.requested;
            }

            target: controls.requested === controls.presented ? null : controls.requested ? controls.contentItem.Window.window : root.Window.window
        }
    }

    Loader {
        id: content

        parent: controls.requested && controls.presented ? controls.contentItem : root
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: parent.left

        asynchronous: true
        // Preloaded once the monitor has had focus so the animation starts immediately
        active: root.Config.osd.enabled && (root.screenState.preload || root.visible)

        sourceComponent: Content {
            monitor: root.monitor
            screenState: root.screenState
        }
    }
}
