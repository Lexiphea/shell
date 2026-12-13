import QtQuick
import QtMultimedia
import qs.services

// Loaded by WallpaperImage only for video wallpapers, so image wallpapers never load Qt Multimedia
VideoOutput {
    id: root

    // Set by WallpaperImage: whether this output should get frames
    property bool fed

    function update(): void {
        if (fed)
            Wallpapers.video.addOutput(root);
        else
            Wallpapers.video.removeOutput(root);
    }

    fillMode: VideoOutput.PreserveAspectCrop

    onFedChanged: update()
    Component.onCompleted: update()
    Component.onDestruction: Wallpapers.video?.removeOutput(root)
}
