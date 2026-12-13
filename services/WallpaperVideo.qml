import QtQuick
import Caelestia.Video
import qs.services
import qs.utils

// Loaded by Wallpapers only once a video wallpaper is used, as Caelestia.Video pulls in Qt Multimedia and FFmpeg
SharedVideo {
    source: Images.isVideo(Wallpapers.current) ? Qt.resolvedUrl(Wallpapers.current) : ""
}
