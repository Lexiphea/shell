pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import M3Shapes
import Caelestia
import Caelestia.Config
import Caelestia.Services
import qs.components
import qs.components.widgets
import qs.services

Item {
    id: root

    readonly property real centerX: width / 2
    readonly property real centerY: height / 2
    readonly property real spacing: Tokens.spacing.medium
    readonly property real maxMagnitude: (implicitWidth - cover.implicitWidth) / 2 - spacing

    ServiceRef {
        service: root.visible ? Audio.cava : null
    }

    // All bars are one path, so a change is one property update and one triangulation instead of one per bar
    Shape {
        anchors.fill: parent
        asynchronous: true
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            id: bars

            // Whole degrees, so the bars aren't recomputed every frame the cover spins without new audio
            readonly property int coverRotation: Math.round(cover.shape.rotation)
            readonly property list<real> edgeDists: {
                CUtils.dependency(coverRotation);
                const count = GlobalConfig.services.visualiserBars;
                const dists = [];
                for (let i = 0; i < count; i++)
                    dists.push(cover.shape.distanceAtAngle(i * 360 / count + 90) + root.spacing + bars.strokeWidth / 2);
                return dists;
            }

            capStyle: root.Tokens.rounding.scale === 0 ? ShapePath.SquareCap : ShapePath.RoundCap
            strokeWidth: 360 / GlobalConfig.services.visualiserBars - root.Tokens.spacing.small / 4
            strokeColor: Colours.palette.m3primary
            fillColor: "transparent"

            PathMultiline {
                paths: {
                    // The wallpaper visualiser can keep the shared audio feed running.
                    if (!root.visible)
                        return [];
                    const values = Audio.cava.values;
                    const count = bars.edgeDists.length;
                    const lines = [];
                    for (let i = 0; i < count; i++) {
                        const angle = i * 2 * Math.PI / count;
                        const cos = Math.cos(angle);
                        const sin = Math.sin(angle);
                        const start = bars.edgeDists[i];
                        const end = start + Math.max(1e-2, Math.min(1, values[i])) * root.maxMagnitude;
                        lines.push([Qt.point(root.centerX + start * cos, root.centerY + start * sin), Qt.point(root.centerX + end * cos, root.centerY + end * sin)]);
                    }
                    return lines;
                }
            }

            Behavior on strokeColor {
                CAnim {}
            }
        }
    }

    CoverArt {
        id: cover

        anchors.centerIn: parent
        shape.shape: MaterialShape.Cookie9Sided
        implicitWidth: Tokens.sizes.dashboard.mediaCoverArtSize
        implicitHeight: Tokens.sizes.dashboard.mediaCoverArtSize
    }
}
