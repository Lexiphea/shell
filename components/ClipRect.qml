import QtQuick
import Caelestia.Components

Item {
    id: root

    property real radius
    property real topLeftRadius: radius
    property real topRightRadius: radius
    property real bottomRightRadius: radius
    property real bottomLeftRadius: radius
    property color color: "transparent"
    // The mask re-renders all content offscreen on every change, so turn it off while a plain clip looks the same
    property bool masked: true
    default property alias contentData: contentItem.data

    Rectangle {
        visible: !root.masked && root.color.a > 0
        anchors.fill: parent
        color: root.color
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomRightRadius: root.bottomRightRadius
        bottomLeftRadius: root.bottomLeftRadius
    }

    Item {
        id: contentItem

        anchors.fill: parent
        clip: !root.masked
    }

    ShaderEffectSource {
        id: source

        hideSource: root.masked
        sourceItem: root.masked ? contentItem : null
    }

    RoundedMask {
        visible: root.masked
        anchors.fill: parent
        source: source
        topLeftRadius: root.topLeftRadius
        topRightRadius: root.topRightRadius
        bottomRightRadius: root.bottomRightRadius
        bottomLeftRadius: root.bottomLeftRadius
        color: root.color
    }

    Behavior on color {
        CAnim {}
    }
}
