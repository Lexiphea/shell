pragma ComponentBehavior: Bound

import QtQuick
import qs.components
import qs.services
import qs.utils

// Crossfades between wallpapers. Videos share one decoder through Wallpapers.video and show their first frame while not playing
Item {
    id: root

    property string source: Wallpapers.current
    property bool playing: true
    property CachingImage current
    property WallpaperLayer original
    property list<CachingImage> images: []
    property bool completed

    // Objects owned by this item can decode without dirtying the window on every load.
    readonly property Item staging: Item {
        width: root.width
        height: root.height
        visible: false
    }

    function releaseOriginal(): void {
        if (original) {
            original.destroy();
            original = null;
        }
    }

    function retire(image: CachingImage): void {
        // Retain only the applied still wallpaper, and only while previewing.
        if (Wallpapers.showPreview && !original && image.path === Wallpapers.actualCurrent && image.path !== source && !Images.isVideo(image.path)) {
            image.opacity = 0;
            original = image;
            return;
        }

        // Detach now. Deferred destruction would request another frame.
        image.parent = null;
        image.destroy();
    }

    function updateImage(): void {
        if (!completed)
            return;

        if (!source) {
            releaseOriginal();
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
            // A cancelled preview can still be loading above the requested image.
            const shown = images.length ? images[images.length - 1] : null;
            if (shown?.path === source) {
                current = shown;
                return;
            }
        }

        if (original && original.path === source) {
            const image = original;
            original = null;
            current = image;
            images.push(image);
            if (image.status === Image.Ready)
                image.fadeIn();
            return;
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

    Connections {
        // Accepting the preview changes actualCurrent without changing source.
        function onActualCurrentChanged(): void {
            if (root.original && root.original.path !== Wallpapers.actualCurrent)
                root.releaseOriginal();
        }

        target: Wallpapers
    }

    Component {
        id: imgComp

        WallpaperLayer {}
    }

    component WallpaperLayer: CachingImage {
        id: img

        function fadeIn(): void {
            anim.restart();
        }

        // A restored image was created before the preview it must now cover.
        z: root.images.indexOf(img)

        anchors.fill: parent

        opacity: 0

        // Join the scene on the first visible frame of the original fade.
        onOpacityChanged: {
            if (opacity > 0 && parent === root.staging)
                parent = root;
        }

        onStatusChanged: {
            if (status === Image.Ready && img !== root.original)
                fadeIn();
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
                    for (const old of root.images.splice(0, index))
                        root.retire(old);
                }
            }
        }

        Loader {
            id: video

            anchors.fill: parent
            // The first frame shows until the backend is ready
            active: Images.isVideo(img.path) && (Wallpapers.video?.ready ?? false)
            source: "WallpaperVideoOutput.qml" // Its own file, so only video wallpapers load Qt Multimedia

            Binding {
                target: video.item
                property: "fed"
                value: img.path === root.source && root.playing
                when: video.item !== null
            }
        }
    }
}
