#include "cachingimageprovider.hpp"

#include <qcoreapplication.h>
#include <qfileinfo.h>
#include <qimagereader.h>
#include <qloggingcategory.h>
#include <qmutex.h>
#include <qpainter.h>
#include <qquickwindow.h>
#include <qthreadpool.h>
#include <qtimer.h>

#include <memory>
#include <stop_token>
#include <utility>

#include "util/video.hpp"
#include "decoder.hpp"
#include "imagecacher.hpp"

namespace {

Q_LOGGING_CATEGORY(lcCProv, "caelestia.images.cacheprovider", QtInfoMsg)

} // namespace

namespace caelestia::shell::images {

using Qt::StringLiterals::operator""_s;

namespace {

struct DecodePool {
    DecodePool() {
        // Decoding uses QtGui, which is torn down after quitting, so drop queued decodes and finish running ones first
        const auto* const app = QCoreApplication::instance();
        QObject::connect(app, &QCoreApplication::aboutToQuit, app, [this] {
            pool.clear();
            pool.waitForDone();
        });
    }

    QThreadPool pool;
};

QThreadPool& decodePool() {
    static DecodePool s_pool;
    return s_pool.pool;
}

using FillMode = CachingImageProvider::FillMode;

DecodeResult decode(const QString& id, const QSize& requestedSize, FillMode fillMode, const std::stop_token& stop = {});

// Windows with the same source and size share this factory. Keep the pixels through
// the first frame so another window doesn't have to decode on its render thread.
class CachingTextureFactory final : public QQuickTextureFactory {
public:
    CachingTextureFactory(const QImage& image, std::function<QImage()> redecode)
        : m_image(image)
        , m_size(image.size())
        , m_redecode(std::move(redecode)) {}

    [[nodiscard]] QSGTexture* createTexture(QQuickWindow* window) const override {
        QImage image;
        {
            const QMutexLocker locker(&m_mutex);
            image = m_image;
            if (!m_uploaded) {
                m_uploaded = true;
                QTimer::singleShot(16, this, [this] {
                    const QMutexLocker guard(&m_mutex);
                    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage) m_image is a value member, not a pointer
                    m_image = {};
                });
            }
        }
        if (image.isNull())
            image = m_redecode();
        return window->createTextureFromImage(image, QQuickWindow::TextureCanUseAtlas);
    }

    [[nodiscard]] QSize textureSize() const override { return m_size; }

    [[nodiscard]] int textureByteCount() const override { return m_size.width() * m_size.height() * 4; }

private:
    mutable QMutex m_mutex;
    mutable bool m_uploaded = false;
    mutable QImage m_image;
    const QSize m_size;
    const std::function<QImage()> m_redecode;
};

class CachingImageResponse final : public QQuickImageResponse {
public:
    CachingImageResponse(const QString& id, const QSize& requestedSize, FillMode fillMode);
    ~CachingImageResponse() override;

    void cancel() override { m_link->stop.request_stop(); }

    [[nodiscard]] QQuickTextureFactory* textureFactory() const override;

    [[nodiscard]] QString errorString() const override;

private:
    // The engine deletes responses it no longer needs (on reload or shutdown) even while their decode is running, so
    // the decode job only reaches the response through this link, which the response clears when it is destroyed
    struct Link {
        std::stop_source stop;
        QMutex mutex;
        CachingImageResponse* response = nullptr;
    };

    std::shared_ptr<Link> m_link = std::make_shared<Link>();
    DecodeResult m_result;
    std::function<QImage()> m_redecode;
};

CachingImageResponse::CachingImageResponse(const QString& id, const QSize& requestedSize, FillMode fillMode)
    : m_redecode([=] {
        return decode(id, requestedSize, fillMode).image;
    }) {
    m_link->response = this;
    decodePool().start([link = m_link, id, requestedSize, fillMode] {
        // Skip queued requests superseded by a new search. Qt still needs the finished signal.
        DecodeResult result =
            link->stop.stop_requested() ? DecodeResult{} : decode(id, requestedSize, fillMode, link->stop.get_token());

        const QMutexLocker locker(&link->mutex);
        if (auto* const response = link->response) {
            // Queued, so the call is dropped if the response is deleted before it runs
            QMetaObject::invokeMethod(
                response,
                [response, result = std::move(result)] {
                    response->m_result = result;
                    emit response->finished();
                },
                Qt::QueuedConnection);
        }
    });
}

CachingImageResponse::~CachingImageResponse() {
    m_link->stop.request_stop();
    const QMutexLocker locker(&m_link->mutex);
    m_link->response = nullptr;
}

QQuickTextureFactory* CachingImageResponse::textureFactory() const {
    return m_result.image.isNull() ? nullptr : new CachingTextureFactory(m_result.image, m_redecode);
}

QString CachingImageResponse::errorString() const {
    return m_result.error;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
DecodeResult decode(const QString& id, const QSize& requestedSize, FillMode fillMode, const std::stop_token& stop) {
    DecodeResult result;
    QString path = QString::fromUtf8(id.toUtf8().percentDecoded());
    if (!path.startsWith(u'/'))
        path.prepend(u'/');

    const QFileInfo sourceInfo(path);
    if (!sourceInfo.exists()) {
        result.error = u"Source file does not exist: "_s + path;
        qCWarning(lcCProv).noquote() << result.error;
        return result;
    }

    QSize size = requestedSize;
    const bool needsW = size.width() <= 0;
    const bool needsH = size.height() <= 0;

    // If both dimensions are missing, return the original directly
    if (needsW && needsH) {
        qCDebug(lcCProv).noquote() << "Given source size is invalid, returning original:" << path;
        result = decodeImage(path, {}, Qt::IgnoreAspectRatio, stop);
        if (result.image.isNull() && !stop.stop_requested())
            qCWarning(lcCProv).noquote() << result.error;
        return result;
    }

    // If one dimension is missing, derive it from the source aspect ratio
    if (needsW || needsH) {
        const QSize sourceSize = QImageReader(path).size();
        if (!sourceSize.isValid() || sourceSize.isEmpty()) {
            result.error = u"Could not determine source size for: "_s + path;
            qCWarning(lcCProv).noquote() << result.error;
            return result;
        }

        if (needsW)
            size.setWidth(qRound(size.height() * sourceSize.width() / static_cast<qreal>(sourceSize.height())));
        else
            size.setHeight(qRound(size.width() * sourceSize.height() / static_cast<qreal>(sourceSize.width())));
    }

    // Only small images (thumbnails, avatars) are cached, as reading those back is far faster than decoding the source.
    // A full-screen decode takes about as long as reading a cached copy. Video frames are always cached: getting one
    // from ffmpeg takes ~250ms, against ~10ms to read it back
    constexpr qint64 k_maxCachedArea = qint64{ 1024 } * 1024;
    const bool cached = util::isVideo(path) || static_cast<qint64>(size.width()) * size.height() <= k_maxCachedArea;
    const auto cachePath = cached ? ImageCacher::cachePathFor(sourceInfo, size, fillMode) : QString();
    if (cached) {
        QImageReader cacheReader(cachePath);
        if (cacheReader.canRead()) {
            result.image = cacheReader.read();
            if (!result.image.isNull())
                return result;
        }
    }

    Qt::AspectRatioMode scaleMode;
    switch (fillMode) {
    case FillMode::Crop:
        scaleMode = Qt::KeepAspectRatioByExpanding;
        break;
    case FillMode::Fit:
        scaleMode = Qt::KeepAspectRatio;
        break;
    case FillMode::Stretch:
        scaleMode = Qt::IgnoreAspectRatio;
        break;
    }

    result = decodeImage(path, size, scaleMode, stop);
    if (stop.stop_requested())
        return {};
    if (result.image.isNull()) {
        qCWarning(lcCProv).noquote() << result.error;
        return result;
    }

    // Crop or pad to the requested size
    if (result.image.size() != size) {
        if (result.image.width() >= size.width() && result.image.height() >= size.height()) {
            result.image = result.image.copy((result.image.width() - size.width()) / 2,
                (result.image.height() - size.height()) / 2, size.width(), size.height());
        } else {
            QImage canvas(size, QImage::Format_ARGB32_Premultiplied);
            canvas.fill(Qt::transparent);

            QPainter painter(&canvas);
            painter.setCompositionMode(QPainter::CompositionMode_Source);
            painter.drawImage(
                (size.width() - result.image.width()) / 2, (size.height() - result.image.height()) / 2, result.image);
            painter.end();
            result.image = std::move(canvas);
        }
    }

    ImageCacher::instance()->schedule(cachePath, result.image);
    return result;
}

} // namespace

CachingImageProvider::CachingImageProvider(FillMode fillMode)
    : m_fillMode(fillMode) {}

QQuickImageResponse* CachingImageProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    return new CachingImageResponse(id, requestedSize, m_fillMode);
}

} // namespace caelestia::shell::images
