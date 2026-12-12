#include <qdir.h>
#include <qimagewriter.h>
#include <qpainter.h>
#include <qprocess.h>
#include <qsignalspy.h>
#include <qtemporarydir.h>
#include <qtest.h>

#include <memory>

#include "Images/cachingimageprovider.hpp"
#include "Images/decoder.hpp"
#include "Images/imageanalyser.hpp"
#include "Services/serviceref.hpp"
#include "cachedgrab.hpp"

using namespace caelestia::shell;
using namespace Qt::StringLiterals;

namespace {

struct Monitor : services::Service {
    int starts = 0;
    int stops = 0;

    void start() override { ++starts; }

    void stop() override { ++stops; }
};

struct Panel : services::ServiceRef {
    int cleanupHandlers() const { return receivers(SIGNAL(destroyed(QObject*))); }
};

class Performance : public QObject {
    Q_OBJECT

private:
    QTemporaryDir temp{ QDir::currentPath() + u"/performance-XXXXXX"_s };

private slots:

    void initTestCase() {
        QVERIFY(temp.isValid());
        qputenv("XDG_CACHE_HOME", temp.path().toUtf8());
    }

    void dashboardLifetime() {
        Monitor monitor;
        constexpr int opens = 10000;
        {
            Panel panel;
            panel.setService(&monitor);
            const int initial = panel.cleanupHandlers();
            for (int i = 1; i < opens; ++i) {
                panel.setService(nullptr);
                panel.setService(&monitor);
            }
            QCOMPARE(panel.cleanupHandlers(), initial);
            QCOMPARE(monitor.starts, opens);
            QCOMPARE(monitor.stops, opens - 1);

            // Another screen still needs the monitor when the first closes.
            Panel second;
            second.setService(&monitor);
            panel.setService(nullptr);
            QCOMPARE(monitor.stops, opens - 1);
            QCOMPARE(monitor.starts, opens);
        }
        QCOMPARE(monitor.stops, opens);
    }

    void notificationIcons() {
        const QString dir = temp.filePath(u"icons/"_s);
        QImage icon(42, 42, QImage::Format_ARGB32);
        icon.fill(Qt::red);
        const QString first = cacheGrab(icon, dir);
        QCOMPARE(QImage(first), icon);
        QCOMPARE(cacheGrab(icon, dir), first);
        icon.setPixelColor(10, 10, Qt::transparent);
        const QString changed = cacheGrab(icon, dir);
        QVERIFY(changed != first);
        QCOMPARE(QImage(changed), icon);
        QCOMPARE(QDir(dir).entryList(QDir::Files).size(), 2);
    }

    void imagePreviews() {
        QImage source(640, 360, QImage::Format_RGB32);
        source.fill(Qt::red);
        QPainter(&source).fillRect(0, 180, 640, 180, Qt::blue);

        // Detect the format by content and exercise both streaming decoders and Qt's fallback.
        const QString path = temp.filePath(u"背景"_s);
        for (const auto* format : { "png", "jpeg", "bmp" }) {
            QImageWriter writer(path, format);
            writer.setProgressiveScanWrite(true);
            QVERIFY2(writer.write(source), qPrintable(writer.errorString()));
            const auto result = images::decodeImage(path, { 80, 80 }, Qt::KeepAspectRatio);
            QVERIFY2(!result.image.isNull(), qPrintable(result.error));
            QCOMPARE(result.image.size(), QSize(80, 45));
            QVERIFY(result.image.pixelColor(40, 10).red() > 240);
            QVERIFY(result.image.pixelColor(40, 35).blue() > 240);
        }
    }

    void cancelledPreview() {
        QImage source(320, 180, QImage::Format_RGB32);
        source.fill(Qt::green);
        const QString path = temp.filePath(u"preview.png"_s);
        QVERIFY(source.save(path));

        images::CachingImageProvider provider(images::ImageCacher::FillMode::Crop);
        std::unique_ptr<QQuickImageResponse> old(provider.requestImageResponse(path, {}));
        QSignalSpy finished(old.get(), &QQuickImageResponse::finished);
        old->cancel();
        std::unique_ptr<QQuickImageResponse> next(provider.requestImageResponse(path, {}));
        QSignalSpy ready(next.get(), &QQuickImageResponse::finished);
        QTRY_COMPARE(finished.count(), 1);
        QTRY_COMPARE(ready.count(), 1);
        std::unique_ptr<QQuickTextureFactory> texture(next->textureFactory());
        QVERIFY(texture);
        QCOMPARE(texture->textureSize(), source.size());
    }

    void videoPreview() {
        const QString path = temp.filePath(u"video.mp4"_s);
        QCOMPARE(QProcess::execute(
                     u"ffmpeg"_s, { u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s, u"color=red:size=640x360"_s,
                                      u"-frames:v"_s, u"1"_s, u"-c:v"_s, u"mpeg4"_s, path }),
            0);
        const QSize box(160, 180);
        QCOMPARE(images::decodeImage(path, box, Qt::KeepAspectRatioByExpanding).image.size(), QSize(320, 180));
        QCOMPARE(images::decodeImage(path, box, Qt::KeepAspectRatio).image.size(), QSize(160, 90));
        QCOMPARE(images::decodeImage(path, box).image.size(), box);

        images::ImageAnalyser cold;
        cold.setSource(path);
        QTRY_VERIFY(cold.luminance() > 0.5);

        // A fresh analyser must be able to reuse the result without running ffmpeg.
        const auto original = qgetenv("PATH");
        qputenv("PATH", temp.path().toUtf8());
        images::ImageAnalyser warm;
        warm.setSource(path);
        QTRY_VERIFY(qFuzzyCompare(warm.luminance(), cold.luminance()));
        QCOMPARE(warm.dominantColour(), cold.dominantColour());
        qputenv("PATH", original);
    }
};

} // namespace

QTEST_GUILESS_MAIN(Performance)
#include "performance.moc"
