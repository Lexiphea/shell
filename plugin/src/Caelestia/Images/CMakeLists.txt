qml_module(caelestia-images
    URI Caelestia.Images
    SOURCES
        cachingimageprovider.cpp
        decoder.cpp
        imagecacher.cpp
        imageanalyser.cpp
        iutils.cpp
        sharedvideo.cpp
    LIBRARIES
        Qt::Gui
        Qt::Quick
        Qt::Multimedia
        Qt::Concurrent
        JPEG::JPEG
        PkgConfig::Avutil
        wuffs
        caelestia-util
)

# The short-lived helper releases codec buffers and libraries after each preview.
pkg_check_modules(Preview IMPORTED_TARGET libavformat libavcodec libavutil libswscale>=8.3)
if(Preview_FOUND)
    add_executable(caelestia-preview videopreview.cpp)
    target_link_libraries(caelestia-preview PRIVATE Qt::Gui PkgConfig::Preview)
    install(TARGETS caelestia-preview DESTINATION "${INSTALL_LIBDIR}")
    cmake_path(ABSOLUTE_PATH INSTALL_LIBDIR BASE_DIRECTORY "${CMAKE_INSTALL_PREFIX}" OUTPUT_VARIABLE preview_dir)
    target_compile_definitions(caelestia-images PRIVATE PREVIEW_DIR="${preview_dir}")
    add_dependencies(caelestia-images caelestia-preview)
endif()
