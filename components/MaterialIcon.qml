pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.services

StyledText {
    id: root

    property real fill
    property int grade: Colours.light ? 0 : -25
    property font fontStyle: Tokens.font.icon.small

    // FILL is a font axis, so animating it through in-between values gave every step its own font engine, kept for the
    // session. Instead the icon only ever renders unfilled or filled, and a filled copy fades in over it while the fill
    // animates, so there are just the two engines per style
    font: Tokens.font.icon.size(fontStyle.pointSize).weight(fontStyle.weight).vaxes(fontStyle.variableAxes).fill(fill >= 1 ? 1 : 0).grade(grade).build()

    Loader {
        anchors.fill: parent
        active: root.fill > 0 && root.fill < 1

        sourceComponent: Text {
            renderType: root.renderType
            textFormat: root.textFormat
            horizontalAlignment: root.horizontalAlignment
            verticalAlignment: root.verticalAlignment
            text: root.text
            color: root.color
            font: Tokens.font.icon.size(root.fontStyle.pointSize).weight(root.fontStyle.weight).vaxes(root.fontStyle.variableAxes).fill(1).grade(root.grade).build()
            opacity: root.fill
        }
    }
}
