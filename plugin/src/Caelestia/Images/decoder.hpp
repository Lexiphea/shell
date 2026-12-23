#pragma once

#include <qimage.h>
#include <qsize.h>
#include <qstring.h>

#include <stop_token>

namespace caelestia::shell::images {

struct DecodeResult {
    QImage image;
    QString error;
};

// Decodes the image at path at the requested size, or its original size if omitted. PNGs go through Wuffs, and JPEGs
// through libjpeg so they can skip most of the work when scaled down. Videos give their first frame through ffmpeg. Qt
// decodes anything else
DecodeResult decodeImage(const QString& path, QSize size = {}, Qt::AspectRatioMode mode = Qt::IgnoreAspectRatio,
    const std::stop_token& stop = {});

} // namespace caelestia::shell::images
