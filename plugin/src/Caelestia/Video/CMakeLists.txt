# Video wallpapers. Separate from Caelestia.Images so Qt Multimedia and FFmpeg only load once a video is shown
qml_module(caelestia-video
    URI Caelestia.Video
    SOURCES
        sharedvideo.cpp
    LIBRARIES
        Qt::Gui
        Qt::Multimedia
        PkgConfig::Avutil
        caelestia-images
)
