#include "decoder.hpp"

#include <qfile.h>
#include <qimagereader.h>
#include <qprocess.h>

#include <jpeglib.h>
#include <wuffs-v0.4.c> // NOLINT(bugprone-suspicious-include): Wuffs ships as a single C file

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <memory>

#include "util/video.hpp"

namespace caelestia::shell::images {

using Qt::StringLiterals::operator""_s;

namespace {

QImage scaledTo(const QImage& image, QSize size) {
    if (image.isNull() || image.size() == size)
        return image;
    return image.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

class PngCallbacks final : public wuffs_aux::DecodeImageCallbacks {
public:
    wuffs_base__pixel_format SelectPixfmt(const wuffs_base__image_config& /*config*/) override {
        // Byte order of QImage::Format_ARGB32_Premultiplied on little-endian
        return wuffs_base__make_pixel_format(WUFFS_BASE__PIXEL_FORMAT__BGRA_PREMUL);
    }
};

QImage decodePng(std::FILE* file, const std::function<QSize(QSize)>& targetFor) {
    PngCallbacks callbacks;
    wuffs_aux::sync_io::FileInput input(file);
    wuffs_aux::DecodeImageResult result = wuffs_aux::DecodeImage(callbacks, input);
    if (!result.error_message.empty())
        return {};

    const auto plane = result.pixbuf.plane(0);
    const QImage image(plane.ptr, static_cast<int>(result.pixbuf.pixcfg.width()),
        static_cast<int>(result.pixbuf.pixcfg.height()), static_cast<qsizetype>(plane.stride),
        QImage::Format_ARGB32_Premultiplied, std::free, result.pixbuf_mem_owner.release());
    return scaledTo(image, targetFor(image.size()));
}

struct JpegError {
    jpeg_error_mgr mgr;
    std::jmp_buf jump;
};

bool hasAllDc(const jpeg_decompress_struct& info) {
    for (int i = 0; i < info.num_components; ++i) {
        if (info.coef_bits[i][0] < 0)
            return false;
    }
    return true;
}

// libjpeg reports errors by longjmp, which skips destructors, so every non-trivial local is created before setjmp
QImage decodeJpeg(std::FILE* file, const std::function<QSize(QSize)>& targetFor) {
    jpeg_decompress_struct info{};
    JpegError error{};
    QImage image;
    QSize target;

    info.err = jpeg_std_error(&error.mgr);
    error.mgr.error_exit = [](j_common_ptr common) {
        // libjpeg reports errors through a callback that must not return, so jump back out of it
        // NOLINTNEXTLINE(modernize-avoid-setjmp-longjmp)
        std::longjmp(reinterpret_cast<JpegError*>(common->err)->jump, 1);
    };
    error.mgr.output_message = [](j_common_ptr) {
    };

    if (setjmp(error.jump)) { // NOLINT(modernize-avoid-setjmp-longjmp)
        jpeg_destroy_decompress(&info);
        return {};
    }

    jpeg_CreateDecompress(&info, JPEG_LIB_VERSION, sizeof(info));
    jpeg_stdio_src(&info, file);
    jpeg_read_header(&info, TRUE);

    const QSize source(static_cast<int>(info.image_width), static_cast<int>(info.image_height));
    target = targetFor(source);

    // libjpeg-turbo can decode at n/8 of the size, skipping most of the work, so use the smallest n that covers target
    const qreal ratio = std::max(
        target.width() / static_cast<qreal>(source.width()), target.height() / static_cast<qreal>(source.height()));
    info.scale_num = std::clamp(static_cast<unsigned int>(std::ceil(ratio * 8)), 1u, 8u);
    info.scale_denom = 8;
    // Byte order of QImage::Format_RGB32 on little-endian
    info.out_color_space = JCS_EXT_BGRA;

    // At 1/8 each pixel is just its block's DC coefficient, and progressive JPEGs send all of those first, so the rest
    // of the file can be skipped. This takes a 4K progressive thumbnail from ~75ms to a fraction of that
    const bool dcOnly = info.scale_num == 1 && jpeg_has_multiple_scans(&info);
    info.buffered_image = dcOnly ? TRUE : FALSE;

    jpeg_start_decompress(&info);
    image = QImage(static_cast<int>(info.output_width), static_cast<int>(info.output_height), QImage::Format_RGB32);

    if (dcOnly) {
        // Some encoders send the DC coefficients of each component in separate scans, so wait for all of them
        for (;;) {
            const int status = jpeg_consume_input(&info);
            if (status == JPEG_REACHED_EOI || (status == JPEG_SCAN_COMPLETED && hasAllDc(info)))
                break;
        }
        jpeg_start_output(&info, info.input_scan_number);
    }

    while (info.output_scanline < info.output_height) {
        JSAMPROW row = image.scanLine(static_cast<int>(info.output_scanline));
        jpeg_read_scanlines(&info, &row, 1);
    }

    if (dcOnly)
        jpeg_finish_output(&info);
    jpeg_destroy_decompress(&info);

    return scaledTo(image, target);
}

DecodeResult decodeVideoFrame(const QString& path, QSize size, Qt::AspectRatioMode mode) {
    // Decode just one frame. Scaling before the pipe avoids sending a full 24 MB 4K bitmap for a thumbnail.
    QStringList args{ u"-nostdin"_s, u"-v"_s, u"error"_s, u"-thread_type"_s, u"slice"_s, u"-i"_s, path, u"-frames:v"_s,
        u"1"_s };
    if (!size.isEmpty()) {
        QString scale = u"scale=%1:%2:flags=area"_s.arg(size.width()).arg(size.height());
        if (mode == Qt::KeepAspectRatioByExpanding)
            scale += u":force_original_aspect_ratio=increase"_s;
        else if (mode == Qt::KeepAspectRatio)
            scale += u":force_original_aspect_ratio=decrease"_s;
        args << u"-vf"_s << scale;
    }
    args << u"-f"_s << u"image2pipe"_s << u"-c:v"_s << u"bmp"_s << u"-"_s;
    QProcess ffmpeg;
    // MP4 and MOV usually have enough information in the container to skip the stream probe. Some
    // MPEG-4 Part 2 files need the probe for ffmpeg to select a video stream.
    const auto run = [&ffmpeg](const QStringList& options) {
        ffmpeg.start(u"ffmpeg"_s, options);
        return ffmpeg.waitForFinished() && ffmpeg.exitStatus() == QProcess::NormalExit;
    };
    const bool quick = path.endsWith(u".mp4"_s, Qt::CaseInsensitive) || path.endsWith(u".mov"_s, Qt::CaseInsensitive);
    bool finished = run(quick ? QStringList{ u"-nofind_stream_info"_s } + args : args);
    if (quick && finished && (ffmpeg.exitCode() != 0 || !ffmpeg.bytesAvailable()))
        finished = run(args);
    if (!finished || ffmpeg.exitCode() != 0) {
        const QString reason = ffmpeg.error() == QProcess::UnknownError
                                   ? QString::fromUtf8(ffmpeg.readAllStandardError()).trimmed()
                                   : ffmpeg.errorString();
        return { .image = {}, .error = u"Failed to decode "_s + path + u": "_s + reason };
    }

    const QImage image = QImage::fromData(ffmpeg.readAllStandardOutput(), "BMP");
    if (image.isNull())
        return { .image = {}, .error = u"Failed to decode "_s + path + u": ffmpeg gave no frame"_s };
    return { .image = image, .error = {} };
}

DecodeResult decodeWithQt(const QString& path, const std::function<QSize(QSize)>& targetFor) {
    QImageReader reader(path);
    const QSize source = reader.size();
    if (source.isValid())
        reader.setScaledSize(targetFor(source));

    QImage image = reader.read();
    if (image.isNull())
        return { .image = {}, .error = u"Failed to decode "_s + path + u": "_s + reader.errorString() };

    if (!source.isValid())
        image = scaledTo(image, targetFor(image.size()));
    return { .image = image, .error = {} };
}

} // namespace

DecodeResult decodeImage(const QString& path, QSize size, Qt::AspectRatioMode mode) {
    if (util::isVideo(path))
        return decodeVideoFrame(path, size, mode);

    const auto targetFor = [size, mode](QSize source) {
        return size.isEmpty() ? source : source.scaled(size, mode);
    };

    // Stream the compressed file into both decoders. This keeps gallery bursts from holding all the
    // originals in memory, and progressive thumbnails stop reading as soon as they have the DC scans.
    const std::unique_ptr<std::FILE, decltype(&std::fclose)> file(
        std::fopen(QFile::encodeName(path).constData(), "rbe"), &std::fclose);
    if (!file)
        return decodeWithQt(path, targetFor);

    char magic[8];
    const auto n = std::fread(magic, 1, sizeof(magic), file.get());
    const QByteArrayView header(magic, static_cast<qsizetype>(n));
    std::rewind(file.get());
    QImage image;
    if (header.startsWith("\x89PNG\r\n\x1a\n"))
        image = decodePng(file.get(), targetFor);
    else if (header.startsWith("\xff\xd8\xff"))
        image = decodeJpeg(file.get(), targetFor);

    if (image.isNull())
        return decodeWithQt(path, targetFor);
    return { .image = image, .error = {} };
}

} // namespace caelestia::shell::images
