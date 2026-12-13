pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.services

Text {
    id: root

    property bool animate: false

    // Most text never animates, so the fade is only created the first time it's asked for
    function ensureTextAnim(): void {
        if (animate && !textBehavior.animation)
            textBehavior.animation = Qt.createComponent("TextChangeAnim.qml").createObject(textBehavior, {
                label: root
            });
    }

    renderType: Text.NativeRendering
    textFormat: Text.PlainText
    color: Colours.palette.m3onSurface
    font: Tokens.font.body.small

    onAnimateChanged: ensureTextAnim()
    Component.onCompleted: ensureTextAnim()

    Behavior on color {
        CAnim {}
    }

    Behavior on text {
        id: textBehavior

        enabled: root.animate
    }
}
