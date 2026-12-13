pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Components
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.components.images
import qs.services

Item {
    id: root

    property alias source: img.path
    property alias text: label.text

    signal clicked

    Layout.fillWidth: true
    implicitHeight: layout.implicitHeight

    ColumnLayout {
        id: layout

        anchors.fill: parent
        spacing: Tokens.spacing.small

        Item {
            id: imgWrapper

            Layout.fillWidth: true
            implicitHeight: width

            StyledRect {
                anchors.fill: parent
                radius: Tokens.rounding.largeIncreased
                color: Colours.tPalette.m3surfaceContainer
            }

            Loader {
                anchors.centerIn: parent

                opacity: img.status === Image.Ready ? 0 : 1
                active: opacity > 0

                sourceComponent: StyledRect {
                    implicitWidth: loadingIndicator.implicitSize + Tokens.padding.large * 2
                    implicitHeight: loadingIndicator.implicitSize + Tokens.padding.large * 2

                    color: Colours.palette.m3primaryContainer
                    radius: Tokens.rounding.full

                    LoadingIndicator {
                        id: loadingIndicator

                        anchors.centerIn: parent
                        containsIcon: true
                        implicitSize: Math.min(imgWrapper.width, imgWrapper.height) * 0.3
                    }
                }

                Behavior on opacity {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }
            }

            // Masked directly below, as ClipRect would render every tile into an offscreen texture of its own
            CachingImage {
                id: img

                anchors.fill: parent
                visible: false
                retainWhileLoading: true
                // Rounded up to 128px steps: tracking the exact layout size would queue a full decode of the
                // source for every size the tile passes through while laying out
                targetSize: {
                    const size = Math.max(128, Math.ceil(width / 128) * 128);
                    return Qt.size(size, size);
                }
                opacity: status === Image.Ready ? 1 : 0

                Behavior on opacity {
                    Anim {
                        type: Anim.SlowEffects
                    }
                }
            }

            RoundedMask {
                anchors.fill: parent
                source: img
                opacity: img.opacity
                topLeftRadius: Tokens.rounding.largeIncreased
                topRightRadius: Tokens.rounding.largeIncreased
                bottomRightRadius: Tokens.rounding.largeIncreased
                bottomLeftRadius: Tokens.rounding.largeIncreased
            }
        }

        StyledText {
            id: label

            Layout.bottomMargin: Tokens.padding.small
            Layout.fillWidth: true
            color: Colours.palette.m3onSurfaceVariant
            font: Tokens.font.label.builders.small.weight(Font.Medium).build()
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
        }
    }

    StateLayer {
        onClicked: root.clicked()
    }
}
