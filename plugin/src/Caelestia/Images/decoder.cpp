#include "decoder.hpp"

#include <qfile.h>
#include <qfileinfo.h>
#include <qimagereader.h>
#include <qprocess.h>
#include <qsemaphore.h>

#include <jpeglib.h>
#include <wuffs-v0.4.c> // NOLINT(bugprone-suspicious-include): Wuffs ships as a single C file

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdint>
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
    explicit PngCallbacks(const std::stop_token& stop)
        : m_stop(stop) {}

    wuffs_base__pixel_format SelectPixfmt(const wuffs_base__image_config& /*config*/) override {
        // Byte order of QImage::Format_ARGB32_Premultiplied on little-endian
        return wuffs_base__make_pixel_format(WUFFS_BASE__PIXEL_FORMAT__BGRA_PREMUL);
    }

    AllocPixbufResult AllocPixbuf(const wuffs_base__image_config& config, bool uninitialized) override {
        // Wuffs also needs a scratch buffer roughly as large as the original pixels. Share the
        // pixel budget across background requests, leaving synchronous texture uploads free to run.
        if (m_stop.stop_possible()) {
            constexpr int k_budget = 256 * 1024 * 1024;
            static QSemaphore s_pixels(k_budget);
            // An oversized image can still run alone.
            const int bytes = static_cast<int>(std::min<std::uint64_t>(config.pixcfg.pixbuf_len(), k_budget));
            s_pixels.acquire(bytes);
            m_release = QSemaphoreReleaser(s_pixels, bytes);
            if (m_stop.stop_requested())
                return { "Cancelled" };
        }
        return DecodeImageCallbacks::AllocPixbuf(config, uninitialized);
    }

private:
    const std::stop_token& m_stop;
    QSemaphoreReleaser m_release;
};

// When a search changes, release the full-size PNG buffers at the next read.
class PngInput final : public wuffs_aux::sync_io::FileInput {
public:
    PngInput(std::FILE* file, std::stop_token stop)
        : FileInput(file)
        , m_stop(std::move(stop)) {}

    std::string CopyIn(wuffs_aux::IOBuffer* dst) override {
        if (m_stop.stop_requested())
            return "Cancelled";
        return FileInput::CopyIn(dst);
    }

private:
    std::stop_token m_stop;
};

QImage decodePng(std::FILE* file, const std::function<QSize(QSize)>& targetFor, const std::stop_token& stop) {
    PngCallbacks callbacks(stop);
    PngInput input(file, stop);
    wuffs_aux::DecodeImageResult result = wuffs_aux::DecodeImage(callbacks, input);
    if (stop.stop_requested() || !result.error_message.empty())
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
QImage decodeJpeg(std::FILE* file, const std::function<QSize(QSize)>& targetFor, std::stop_token stop) {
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
    // Progressive JPEGs can spend most of the decode reading scans before
    // the first output row. Stop superseded previews inside that work too.
    jpeg_progress_mgr progress{};
    if (stop.stop_possible()) {
        info.client_data = &stop;
        progress.progress_monitor = [](j_common_ptr common) {
            if (static_cast<const std::stop_token*>(common->client_data)->stop_requested())
                common->err->error_exit(common);
        };
        info.progress = &progress;
    }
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

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
DecodeResult decodeVideoFrame(const QString& path, QSize size, Qt::AspectRatioMode mode) {
    bool quick = path.endsWith(u".mp4"_s, Qt::CaseInsensitive) || path.endsWith(u".mov"_s, Qt::CaseInsensitive);
#ifdef PREVIEW_DIR
    if (quick && !size.isEmpty() && path.startsWith(u'/')) {
        static const QString k_helper = [] {
            const QString dir = qEnvironmentVariable("CAELESTIA_LIB_DIR");
            const auto name = u"/caelestia-preview"_s;
            return !dir.isEmpty() && QFileInfo(dir + name).isExecutable() ? dir + name
                                                                          : QStringLiteral(PREVIEW_DIR) + name;
        }();
        QProcess preview;
        preview.start(
            k_helper, { path, QString::number(size.width()), QString::number(size.height()), QString::number(mode) });
        // When the helper rejects a clip, go straight to full stream detection.
        quick = false;
        if (preview.waitForFinished() && preview.exitStatus() == QProcess::NormalExit && preview.exitCode() == 0) {
            const auto frame = QImage::fromData(preview.readAllStandardOutput(), "BMP");
            if (!frame.isNull())
                return { .image = frame, .error = {} };
        }
    }
#endif

    // Decode just one frame. Scaling before the pipe avoids sending a full 24 MB 4K bitmap for a thumbnail.
    QStringList args{
        u"-nostdin"_s,
        u"-v"_s,
        u"error"_s,
        u"-thread_type"_s,
        u"slice"_s,
        u"-i"_s,
        path,
        u"-frames:v"_s,
        u"1"_s,
    };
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

struct FileCloser {
    void operator()(std::FILE* file) const { std::fclose(file); }
};

} // namespace

DecodeResult decodeImage(const QString& path, QSize size, Qt::AspectRatioMode mode, const std::stop_token& stop) {
    if (util::isVideo(path))
        return decodeVideoFrame(path, size, mode);

    const auto targetFor = [size, mode](QSize source) {
        return size.isEmpty() ? source : source.scaled(size, mode);
    };

    // Stream the compressed file into both decoders. This keeps gallery bursts from holding all the
    // originals in memory, and progressive thumbnails stop reading as soon as they have the DC scans.
    const std::unique_ptr<std::FILE, FileCloser> file(std::fopen(QFile::encodeName(path).constData(), "rbe"));
    if (!file)
        return decodeWithQt(path, targetFor);

    char magic[8];
    const auto n = std::fread(magic, 1, sizeof(magic), file.get());
    const QByteArrayView header(magic, static_cast<qsizetype>(n));
    if (std::fseek(file.get(), 0, SEEK_SET) != 0)
        return decodeWithQt(path, targetFor);
    QImage image;
    if (header.startsWith("\x89PNG\r\n\x1a\n"))
        image = decodePng(file.get(), targetFor, stop);
    else if (header.startsWith("\xff\xd8\xff"))
        image = decodeJpeg(file.get(), targetFor, stop);

    if (stop.stop_requested())
        return {};
    if (image.isNull())
        return decodeWithQt(path, targetFor);
    return { .image = image, .error = {} };
}

} // namespace caelestia::shell::images
