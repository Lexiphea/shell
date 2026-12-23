#include "imageanalyser.hpp"

#include <qdatastream.h>
#include <qdir.h>
#include <qfuturewatcher.h>
#include <qimage.h>
#include <qimagereader.h>
#include <qloggingcategory.h>
#include <qquickitemgrabresult.h>
#include <qquickwindow.h>
#include <qtconcurrentrun.h>

#include "util/video.hpp"
#include "decoder.hpp"
#include "imagecacher.hpp"

namespace {

Q_LOGGING_CATEGORY(lcImageAnalyser, "caelestia.imageanalyser", QtInfoMsg)

} // namespace

namespace caelestia::shell::images {

ImageAnalyser::ImageAnalyser(QObject* parent)
    : QObject(parent)
    , m_futureWatcher(new QFutureWatcher<AnalyseResult>(this))
    , m_sourceItem(nullptr)
    , m_rescaleSize(128)
    , m_dominantColour(0, 0, 0)
    , m_luminance(0) {
    QObject::connect(m_futureWatcher, &QFutureWatcher<AnalyseResult>::finished, this, [this] {
        if (!m_futureWatcher->future().isResultReadyAt(0)) {
            return;
        }

        const auto result = m_futureWatcher->result();
        if (m_dominantColour != result.first) {
            m_dominantColour = result.first;
            emit dominantColourChanged();
        }
        if (!qFuzzyCompare(m_luminance + 1.0, result.second + 1.0)) {
            m_luminance = result.second;
            emit luminanceChanged();
        }
    });
}

QString ImageAnalyser::source() const {
    return m_source;
}

void ImageAnalyser::setSource(const QString& source) {
    if (m_source == source) {
        return;
    }

    m_source = source;
    emit sourceChanged();

    if (m_sourceItem) {
        m_sourceItem = nullptr;
        emit sourceItemChanged();
    }

    requestUpdate();
}

QQuickItem* ImageAnalyser::sourceItem() const {
    return m_sourceItem;
}

void ImageAnalyser::setSourceItem(QQuickItem* sourceItem) {
    if (m_sourceItem == sourceItem) {
        return;
    }

    m_sourceItem = sourceItem;
    emit sourceItemChanged();

    if (!m_source.isEmpty()) {
        m_source.clear();
        emit sourceChanged();
    }

    requestUpdate();
}

int ImageAnalyser::rescaleSize() const {
    return m_rescaleSize;
}

void ImageAnalyser::setRescaleSize(int rescaleSize) {
    if (m_rescaleSize == rescaleSize) {
        return;
    }

    m_rescaleSize = rescaleSize;
    emit rescaleSizeChanged();

    requestUpdate();
}

QColor ImageAnalyser::dominantColour() const {
    return m_dominantColour;
}

qreal ImageAnalyser::luminance() const {
    return m_luminance;
}

void ImageAnalyser::requestUpdate() {
    if (m_source.isEmpty() && !m_sourceItem) {
        return;
    }

    if (!m_sourceItem || (m_sourceItem->window() && m_sourceItem->window()->isVisible() && m_sourceItem->width() > 0 &&
                             m_sourceItem->height() > 0)) {
        update();
    } else {
        if (!m_sourceItem->window()) {
            QObject::connect(m_sourceItem, &QQuickItem::windowChanged, this, &ImageAnalyser::requestUpdate,
                Qt::SingleShotConnection);
        } else if (!m_sourceItem->window()->isVisible()) {
            QObject::connect(m_sourceItem->window(), &QQuickWindow::visibleChanged, this, &ImageAnalyser::requestUpdate,
                Qt::SingleShotConnection);
        }
        if (m_sourceItem->width() <= 0) {
            QObject::connect(
                m_sourceItem, &QQuickItem::widthChanged, this, &ImageAnalyser::requestUpdate, Qt::SingleShotConnection);
        }
        if (m_sourceItem->height() <= 0) {
            QObject::connect(m_sourceItem, &QQuickItem::heightChanged, this, &ImageAnalyser::requestUpdate,
                Qt::SingleShotConnection);
        }
    }
}

void ImageAnalyser::update() {
    if (m_futureWatcher->isRunning()) {
        m_futureWatcher->cancel();
    }

    if (m_sourceItem) {
        const QSharedPointer<const QQuickItemGrabResult> grabResult = m_sourceItem->grabToImage();
        if (!grabResult) {
            QObject::connect(m_sourceItem, &QQuickItem::windowChanged, this, &ImageAnalyser::requestUpdate,
                Qt::SingleShotConnection);
            return;
        }
        QObject::connect(grabResult.data(), &QQuickItemGrabResult::ready, this, [grabResult, this] {
            m_futureWatcher->setFuture(
                QtConcurrent::run(&ImageAnalyser::analyse, grabResult->image(), m_rescaleSize, QString()));
        });
    } else {
        // Copy the members, the UI thread can change them while this runs
        m_futureWatcher->setFuture(
            QtConcurrent::run([source = m_source, rescaleSize = m_rescaleSize](QPromise<AnalyseResult>& promise) {
                // Cache the two values we actually use. Re-analysing a JPEG thumbnail changes the colours, and
                // QImageReader can't probe video sizes, so those used to start ffmpeg on every preview.
                const QSize bounds(rescaleSize, rescaleSize);
                const QString path =
                    ImageCacher::cachePathFor(QFileInfo(source), bounds, ImageCacher::FillMode::Fit, u"colour");
                QFile file(path);
                if (!path.isEmpty() && file.open(QIODevice::ReadOnly)) {
                    QDataStream stream(&file);
                    quint32 colour;
                    qreal luminance;
                    stream >> colour >> luminance;
                    if (stream.status() == QDataStream::Ok && luminance >= 0 && luminance <= 1) {
                        promise.addResult(qMakePair(QColor::fromRgb(colour), luminance));
                        return;
                    }
                }

                const QSize size = util::isVideo(source) ? QSize() : QImageReader(source).size();
                const auto result = decodeImage(source,
                    size.isValid() && size.width() <= rescaleSize && size.height() <= rescaleSize ? QSize() : bounds,
                    Qt::KeepAspectRatio);
                if (result.image.isNull()) {
                    qCWarning(lcImageAnalyser).noquote() << result.error;
                    return;
                }
                analyse(promise, result.image, rescaleSize, path);
            }));
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void ImageAnalyser::analyse(
    QPromise<AnalyseResult>& promise, const QImage& image, int rescaleSize, const QString& cachePath) {
    if (image.isNull()) {
        qCWarning(lcImageAnalyser) << "analyse: image is null";
        return;
    }

    QImage img = image;

    if (rescaleSize > 0 && (img.width() > rescaleSize || img.height() > rescaleSize)) {
        img = img.scaled(rescaleSize, rescaleSize, Qt::KeepAspectRatio, Qt::FastTransformation);
    }

    if (promise.isCanceled()) {
        return;
    }

    if (img.format() != QImage::Format_ARGB32) {
        img = img.convertToFormat(QImage::Format_ARGB32);
    }

    if (promise.isCanceled()) {
        return;
    }

    const uchar* data = img.constBits();
    const int width = img.width();
    const int height = img.height();
    const qsizetype bytesPerLine = img.bytesPerLine();

    std::unordered_map<quint32, int> colours;
    qreal totalLuminance = 0.0;
    int count = 0;

    for (int y = 0; y < height; ++y) {
        const uchar* line = data + y * bytesPerLine;
        for (int x = 0; x < width; ++x) {
            if (promise.isCanceled()) {
                return;
            }

            const uchar* pixel = line + (static_cast<qsizetype>(x) * 4);

            if (pixel[3] == 0) {
                continue;
            }

            const auto mr = static_cast<quint32>(pixel[2] & 0xF8u);
            const auto mg = static_cast<quint32>(pixel[1] & 0xF8u);
            const auto mb = static_cast<quint32>(pixel[0] & 0xF8u);
            ++colours[(mr << 16u) | (mg << 8u) | mb];

            const qreal r = pixel[2] / 255.0;
            const qreal g = pixel[1] / 255.0;
            const qreal b = pixel[0] / 255.0;
            totalLuminance += std::sqrt(0.299 * r * r + 0.587 * g * g + 0.114 * b * b);
            ++count;
        }
    }

    quint32 dominantColour = 0;
    int maxCount = 0;
    for (const auto& [colour, colourCount] : colours) {
        if (promise.isCanceled()) {
            return;
        }

        if (colourCount > maxCount) {
            dominantColour = colour;
            maxCount = colourCount;
        }
    }

    const QColor colour((0xFFu << 24u) | dominantColour);
    const qreal luminance = count == 0 ? 0.0 : totalLuminance / count;
    promise.addResult(qMakePair(colour, luminance));

    if (!cachePath.isEmpty() && QDir().mkpath(ImageCacher::cacheDir())) {
        QFile file(cachePath);
        if (file.open(QIODevice::WriteOnly)) {
            QDataStream stream(&file);
            stream << colour.rgb() << luminance;
        }
    }
}

} // namespace caelestia::shell::images
