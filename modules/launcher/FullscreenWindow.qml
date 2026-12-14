pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Hyprland
import Quickshell.Wayland
import Caelestia.Blobs
import Caelestia.Config
import qs.components
import qs.components.containers
import qs.services

// The launcher over a fullscreen window. Hyprland sends no frames to the drawers surface while it
// is hidden under one, so that surface can never raise itself. This one is mapped on the overlay
// layer for as long as the launcher is open, and leaves nothing over the fullscreen window after.
StyledWindow {
    id: root

    required property ScreenState screenState
    required property var panels
    required property bool fullscreen

    name: "launcher"
    visible: launcher.shouldBeActive || launcher.visible
    WlrLayershell.exclusionMode: ExclusionMode.Ignore
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.keyboardFocus: WlrKeyboardFocus.OnDemand

    mask: Region {
        x: launcher.x
        y: launcher.y
        width: launcher.width
        height: launcher.height
    }

    anchors.top: true
    anchors.bottom: true
    anchors.left: true
    anchors.right: true

    HyprlandFocusGrab {
        active: launcher.shouldBeActive
        windows: [root]
        onCleared: root.screenState.launcher = false
    }

    Item {
        anchors.fill: parent
        opacity: blobGroup.color.a

        BlobGroup {
            id: blobGroup

            color: Colours.tPalette.m3surface
            smoothing: root.contentItem.Config.border.smoothing
            replaceUnderneath: true
        }

        // The screen edge the launcher grows out of, kept just out of view
        BlobInvertedRect {
            readonly property real border: -anchors.margins - 2

            anchors.fill: parent
            anchors.margins: -50
            group: blobGroup
            borderLeft: border
            borderRight: border
            borderTop: border
            borderBottom: border
        }

        BlobRect {
            id: background

            group: blobGroup
            x: launcher.x
            y: launcher.y
            implicitWidth: launcher.width
            implicitHeight: launcher.height
            radius: Tokens.rounding.extraLarge
            deformScale: (0.1 * Config.appearance.deformScale) / 10000
        }
    }

    Wrapper {
        id: launcher

        screen: root.screen
        screenState: root.screenState
        panels: root.panels
        available: root.fullscreen
        preload: false

        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom

        transform: Matrix4x4 {
            matrix: background.deformMatrix
        }
    }
}
