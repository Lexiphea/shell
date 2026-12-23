#include <qfile.h>
#include <qimage.h>
#include <qscopeguard.h>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

namespace {

// Common MP4 wallpapers start with an independently decodable H.264 frame. Leave stream selection,
// rotation, edit lists and other codecs to the normal ffmpeg pipeline.
bool firstVideoFrame(const QString& path, QSize size, Qt::AspectRatioMode mode, QImage& image) {
    AVFormatContext* input = nullptr;
    if (avformat_open_input(&input, QFile::encodeName(path).constData(), av_find_input_format("mov"), nullptr) < 0)
        return false;
    const auto close = qScopeGuard([&] {
        avformat_close_input(&input);
    });

    if (input->nb_streams == 0)
        return false;
    const auto* params = input->streams[0]->codecpar;
    if (params->codec_id != AV_CODEC_ID_H264 || params->nb_coded_side_data ||
        // NOLINTNEXTLINE(bugprone-signed-bitwise): FFmpeg declares its flags as int
        (input->streams[0]->disposition & AV_DISPOSITION_ATTACHED_PIC))
        return false;
    for (unsigned i = 1; i < input->nb_streams; ++i) {
        if (input->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO)
            return false;
    }

    const auto* codec = avcodec_find_decoder(params->codec_id);
    auto* ctx = avcodec_alloc_context3(codec);
    auto* packet = av_packet_alloc();
    auto* frame = av_frame_alloc();
    auto* out = av_frame_alloc();
    auto* scale = sws_alloc_context();
    const auto release = qScopeGuard([&] {
        avcodec_free_context(&ctx);
        av_packet_free(&packet);
        av_frame_free(&frame);
        av_frame_free(&out);
        sws_freeContext(scale);
    });
    if (!codec || !ctx || !packet || !frame || !out || !scale)
        return false;

    // Drain immediately. Otherwise the decoder buffers several extra 4K frames for reordering.
    if (av_read_frame(input, packet) < 0 || packet->stream_index != 0 || packet->pts != 0 ||
        // NOLINTNEXTLINE(bugprone-signed-bitwise): FFmpeg declares its flags as int
        !(packet->flags & AV_PKT_FLAG_KEY) || (packet->flags & AV_PKT_FLAG_DISCARD) ||
        avcodec_parameters_to_context(ctx, params) < 0 || avcodec_open2(ctx, codec, nullptr) < 0 ||
        avcodec_send_packet(ctx, packet) < 0 || avcodec_send_packet(ctx, nullptr) < 0 ||
        avcodec_receive_frame(ctx, frame) < 0 || frame->format != AV_PIX_FMT_YUV420P ||
        av_frame_get_side_data(frame, AV_FRAME_DATA_DISPLAYMATRIX))
        return false;

    // Match the ffmpeg scale filter's nearest-integer rounding and BMP colour conversion.
    if (mode != Qt::IgnoreAspectRatio) {
        const QSize fitted(static_cast<int>(av_rescale(size.height(), frame->width, frame->height)),
            static_cast<int>(av_rescale(size.width(), frame->height, frame->width)));
        size = mode == Qt::KeepAspectRatio ? size.boundedTo(fitted) : size.expandedTo(fitted);
    }
    scale->flags = SWS_AREA;
    out->width = size.width();
    out->height = size.height();
    out->format = AV_PIX_FMT_BGR24;
    out->colorspace = AVCOL_SPC_RGB;
    out->color_range = AVCOL_RANGE_JPEG;
    if (sws_scale_frame(scale, out, frame) < 0)
        return false;

    const QImage pixels(out->data[0], out->width, out->height, out->linesize[0], QImage::Format_BGR888);
    image = pixels.convertToFormat(QImage::Format_RGB32);
    return !image.isNull();
}

} // namespace

// NOLINTNEXTLINE(misc-const-correctness): standard signature
int main(int argc, char** argv) {
    if (argc != 5)
        return 1;
    QImage image;
    QFile output;
    const QSize size(QString::fromLatin1(argv[2]).toInt(), QString::fromLatin1(argv[3]).toInt());
    const int mode = QString::fromLatin1(argv[4]).toInt();
    if (size.isEmpty() || mode < Qt::IgnoreAspectRatio || mode > Qt::KeepAspectRatioByExpanding ||
        !firstVideoFrame(QFile::decodeName(argv[1]), size, static_cast<Qt::AspectRatioMode>(mode), image))
        return 1;
    return output.open(stdout, QIODevice::WriteOnly) && image.save(&output, "BMP") ? 0 : 1;
}
