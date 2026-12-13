pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components.controls
import qs.services
import qs.modules.nexus.common

// Edits a config list of small objects in place: one row of text fields per item, plus an add row.
// Each field is { key, label, icon?, preview?, validate?, errorText? }. A field with preview shows the
// Material Symbol named by its own text, and one with validate (regex or function) only saves valid text.
ColumnLayout {
    id: root

    required property var list // Config list node: values, at(), insert(), remove()
    required property list<var> fields
    property int columns: fields.length
    property alias addLabel: addRow.text

    Layout.fillWidth: true
    spacing: Tokens.spacing.extraSmall / 2

    Repeater {
        model: root.list.values

        ConnectedRect {
            id: entry

            required property var modelData
            required property int index

            Layout.fillWidth: true
            implicitHeight: entryLayout.implicitHeight + Tokens.padding.medium * 2
            first: index === 0

            RowLayout {
                id: entryLayout

                anchors.fill: parent
                anchors.margins: Tokens.padding.medium
                anchors.leftMargin: Tokens.padding.largeIncreased
                spacing: Tokens.spacing.small

                GridLayout {
                    Layout.fillWidth: true
                    columns: root.columns
                    rowSpacing: Tokens.spacing.small
                    columnSpacing: Tokens.spacing.small

                    Repeater {
                        model: root.fields

                        StyledTextField {
                            required property var modelData

                            Layout.fillWidth: true
                            Layout.preferredWidth: 1 // Share the row evenly regardless of content
                            placeholderText: modelData.label
                            leadingIcon: modelData.preview ? text : (modelData.icon ?? "")
                            text: entry.modelData[modelData.key] ?? ""
                            validate: modelData.validate
                            errorText: modelData.errorText ?? ""
                            isError: !valid
                            inputMethodHints: Qt.ImhNoAutoUppercase | Qt.ImhNoPredictiveText
                            onEditingFinished: {
                                if (valid && text !== (entry.modelData[modelData.key] ?? ""))
                                    root.list.at(entry.index)[modelData.key] = text;
                            }
                        }
                    }
                }

                IconButton {
                    type: IconButton.Text
                    isRound: true
                    icon: "delete"
                    inactiveOnColour: Colours.palette.m3error
                    font: Tokens.font.icon.medium
                    label.fill: 0
                    onClicked: root.list.remove(entry.index)
                }
            }
        }
    }

    RowButton {
        id: addRow

        first: root.list.values.length === 0
        last: true
        icon: "add"
        onClicked: {
            const item = {};
            for (const field of root.fields)
                item[field.key] = "";
            root.list.insert(item);
        }
    }
}
