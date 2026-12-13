pragma ComponentBehavior: Bound

import QtQuick
import QtMultimedia
import qs.components
import qs.services
import qs.utils

// Crossfades between wallpapers. Videos share one decoder through Wallpapers.video and show their first frame while not playing
Item {
    id: root

    property string source: Wallpapers.current
    property bool playing: true
    property CachingImage current
    property list<CachingImage> images: []
    property bool completed

    // Objects owned by this item can decode without dirtying the window on every load.
    readonly property Item staging: Item {
        width: root.width
        height: root.height
        visible: false
    }

    function updateImage(): void {
        if (!completed)
            return;

        if (!source) {
            const oldImages = images.slice();
            images = [];
            current = null;
            for (const image of oldImages)
                image.destroy();
            return;
        }

        // Superseded loads have never been visible. Cancel them before starting the next decode.
        if (current && current.status !== Image.Ready) {
            images.pop();
            current.destroy();
        }

        // Video outputs and scaled screens need their window from the start.
        current = imgComp.createObject(Screen.devicePixelRatio === 1 && !Images.isVideo(source) ? staging : root);
        images.push(current);
        current.path = source;
    }

    onSourceChanged: updateImage()

    Component.onCompleted: {
        completed = true;
        updateImage();
    }

    Component {
        id: imgComp

        CachingImage {
            id: img

            anchors.fill: parent

            opacity: 0

            // Join the scene on the first visible frame of the original fade.
            onOpacityChanged: {
                if (opacity > 0 && parent === root.staging)
                    parent = root;
            }

            onStatusChanged: {
                if (status === Image.Ready)
                    anim.start();
            }

            Anim on opacity {
                id: anim

                type: Anim.SlowEffects
                running: false
                from: 0
                to: 1

                // Once opaque, this image covers every older layer, even during rapid previews.
                onFinished: {
                    const index = root.images.indexOf(img);
                    if (index > 0) {
                        for (const old of root.images.splice(0, index)) {
                            // Detach now. Deferred destruction would request another frame.
                            old.parent = null;
                            old.destroy();
                        }
                    }
                }
            }

            Loader {
                anchors.fill: parent
                // The first frame shows until the backend is ready
                active: Images.isVideo(img.path) && Wallpapers.video.ready

                sourceComponent: VideoOutput {
                    id: videoOut

                    readonly property bool fed: img.path === root.source && root.playing

                    function update(): void {
                        if (fed)
                            Wallpapers.video.addOutput(videoOut);
                        else
                            Wallpapers.video.removeOutput(videoOut);
                    }

                    fillMode: VideoOutput.PreserveAspectCrop

                    onFedChanged: update()
                    Component.onCompleted: update()
                    Component.onDestruction: Wallpapers.video.removeOutput(videoOut)
                }
            }
        }
    }
}
