import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components.controls
import qs.modules.nexus.common

// A text setting that saves when editing finishes (Enter or focus loss)
ConnectedRect {
    id: root

    property alias label: field.placeholderText
    property alias icon: field.leadingIcon
    property alias supportingText: field.supportingText
    property string value

    signal edited(text: string)

    Layout.fillWidth: true
    implicitHeight: field.implicitHeight + Tokens.padding.medium * 2

    StyledTextField {
        id: field

        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        anchors.leftMargin: Tokens.padding.largeIncreased
        anchors.rightMargin: Tokens.padding.largeIncreased

        text: root.value
        inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
        onEditingFinished: {
            if (text !== root.value)
                root.edited(text);
        }
    }
}
