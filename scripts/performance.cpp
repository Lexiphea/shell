#include <qdir.h>
#include <qguiapplication.h>
#include <qimagewriter.h>
#include <qpainter.h>
#include <qprocess.h>
#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgtexture.h>
#include <qsignalspy.h>
#include <qtemporarydir.h>
#include <qtest.h>

#include <memory>

#include "Blobs/blobgroup.hpp"
#include "Blobs/blobinvertedrect.hpp"
#include "Blobs/blobrect.hpp"
#include "Components/calendargrid.hpp"
#include "Components/focusglowparticles.hpp"
#include "Config/fontbuilder.hpp"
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
        qputenv("CAELESTIA_LIB_DIR", QCoreApplication::applicationDirPath().toUtf8());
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

    void frameCoverage() {
        struct Frame : blobs::BlobInvertedRect {
            using BlobInvertedRect::updatePaintNode;
            using BlobInvertedRect::updatePolish;
        };

        blobs::BlobGroup group;
        group.setSmoothing(20);
        Frame frame;
        frame.setGroup(&group);
        frame.setSize(QSizeF(800, 600));
        frame.setBorderLeft(50);
        frame.setBorderTop(30);
        frame.setBorderRight(10);
        frame.setBorderBottom(20);

        blobs::BlobRect panel;
        panel.setSize(QSizeF(100, 60));
        panel.setPosition({ 100, 20 });
        panel.setDeformScale(0);
        panel.setGroup(&group);

        std::unique_ptr<QSGNode> node;
        const auto checkFrame = [&](int radius, float inset) {
            frame.setRadius(radius);
            frame.updatePolish();
            node.reset(frame.updatePaintNode(node.release(), nullptr));
            QVERIFY(node);
            const auto* geometry = static_cast<QSGGeometryNode*>(node.get())->geometry();
            QCOMPARE(geometry->vertexCount(), 8);
            const auto* v = geometry->vertexDataAsTexturedPoint2D();
            QCOMPARE(v[4].x, 50 + inset);
            QCOMPARE(v[4].y, 30 + inset);
            QCOMPARE(v[6].x, 790 - inset);
            QCOMPARE(v[6].y, 580 - inset);
        };

        checkFrame(0, 22);
        panel.setX(180);
        checkFrame(0, 22);
        const auto* material =
            static_cast<const blobs::BlobMaterial*>(static_cast<QSGGeometryNode*>(node.get())->material());
        QCOMPARE(material->m_rects[0].cx, 230.0f);
        checkFrame(8, 30);
        checkFrame(32, 40);
        // Parked above the screen, then partway back through the blend zone.
        panel.setY(-35);
        checkFrame(0, 2);
        {
            blobs::BlobRect right;
            right.setSize({ 40, 100 });
            right.setDeformScale(0);
            right.setGroup(&group);
            right.setPosition({ 793, 100 });
            checkFrame(0, 4);
            right.setX(785);
            checkFrame(0, 22);
        }
        panel.setY(-34.75);
        checkFrame(0, 2.25f);
        panel.setY(-35);
        checkFrame(8, 30);
        panel.setY(-40); // Deep enough to sink the border
        checkFrame(0, 22);
        panel.setY(20);
        checkFrame(0, 22);
        group.setSmoothing(1);
        checkFrame(0, 2);
    }

    void panelCoverage() {
        struct Rect : blobs::BlobRect {
            using BlobRect::updatePaintNode;
            using BlobRect::updatePolish;

            void stretch() { m_deformMatrix.scale(1.25f, 1.0f); }
        };

        blobs::BlobGroup group;
        group.setSmoothing(20);
        blobs::BlobInvertedRect frame;
        frame.setSize({ 800, 600 });
        frame.setGroup(&group);
        Rect panel;
        panel.setSize({ 100, 60 });
        panel.setDeformScale(0);
        panel.setGroup(&group);

        std::unique_ptr<QSGNode> node;
        const auto checkPanel = [&](QPointF position, float padX, float padY) {
            panel.setPosition(position);
            panel.updatePolish();
            node.reset(panel.updatePaintNode(node.release(), nullptr));
            QVERIFY(node);
            const auto* n = static_cast<QSGGeometryNode*>(node.get());
            const auto* v = n->geometry()->vertexDataAsTexturedPoint2D();
            QCOMPARE(v[0].x, -padX);
            QCOMPARE(v[0].y, -padY);
            QCOMPARE(v[3].x, 100 + padX);
            QCOMPARE(v[3].y, 60 + padY);
            const auto* mat = static_cast<const blobs::BlobMaterial*>(n->material());
            for (int i = 0; i < 4; ++i) {
                QCOMPARE(mat->m_paddedX + v[i].tx * mat->m_paddedW, static_cast<float>(position.x()) + v[i].x);
                QCOMPARE(mat->m_paddedY + v[i].ty * mat->m_paddedH, static_cast<float>(position.y()) + v[i].y);
            }
        };

        checkPanel({ 200, -65 }, 20, 6);
        checkPanel({ 805, 100 }, 6, 20);
        checkPanel({ 805, -65 }, 6, 6);
        checkPanel({ 200, 200 }, 20, 20);
        checkPanel({ 240, 220 }, 20, 20); // Same local quad, new shader coordinates
        panel.stretch();
        checkPanel({ 805, 100 }, 32.5f, 32.5f);
    }

    void panelPairs() {
        struct Frame : blobs::BlobInvertedRect {
            using BlobShape::m_cachedRects;
            using BlobShape::updatePolish;
        };

        struct PanelRect : blobs::BlobRect {
            mutable int checks = 0;

            bool isExcluded(const BlobShape* other) const override {
                ++checks;
                return BlobRect::isExcluded(other);
            }
        };

        blobs::BlobGroup group;
        group.setSmoothing(20);
        Frame frame;
        frame.setSize({ 800, 600 });
        frame.setGroup(&group);
        PanelRect left, right, far;
        for (auto* panel : { &left, &right, &far }) {
            panel->setSize({ 100, 60 });
            panel->setRadius(16);
            panel->setGroup(&group);
        }
        left.setPosition({ 100, 100 });
        right.setPosition({ 200, 100 });
        far.setPosition({ 600, 100 });
        frame.updatePolish();
        const auto& rects = frame.m_cachedRects;
        QCOMPARE(rects.size(), 3);
        QCOMPARE(rects[0].radius[0], 2.0f);
        QCOMPARE(rects[2].radius[0], 16.0f);
        // Each pair needs at most one check in each direction.
        QVERIFY(left.checks + right.checks + far.checks <= 6);

        auto excluded = right.exclude();
        excluded.append(&excluded, &left);
        frame.updatePolish();
        QCOMPARE(rects[0].excludeMask, 2u);
        QCOMPARE(rects[1].excludeMask, 1u);
        QCOMPARE(rects[2].excludeMask, 0u);
        QCOMPARE(rects[0].radius[0], 16.0f);

        excluded.clear(&excluded);
        right.setX(210);
        frame.updatePolish();
        QCOMPARE(rects[0].excludeMask, 0u);
        QCOMPARE(rects[1].excludeMask, 0u);
        QCOMPARE(rects[0].radius[0], 8.0f);
        QCOMPARE(rects[1].radius[3], 8.0f);
    }

    void focusGlowRest() {
        components::FocusGlowParticles glow;
        glow.setSize(QSizeF(800, 600));
        const QRectF first(20, 20, 320, 480);
        const QRectF second(400, 20, 320, 480);
        glow.setStripRect(first);
        glow.setGain(1.0);

        // Staying on one window does not imply that the user stopped typing.
        QTRY_VERIFY_WITH_TIMEOUT(glow.time() >= 3.25, 5000);
        glow.setShimmerPaused(true);
        const auto resting = glow.time();
        QTest::qWait(250);
        QCOMPARE(glow.time(), resting);
        QCOMPARE(glow.gain(), 1.0);
        QCOMPARE(glow.stripRect(), first);

        glow.setWidth(810);
        QTest::qWait(150);
        QCOMPARE(glow.time(), resting);
        glow.setShimmerPaused(false);
        QTRY_VERIFY(glow.time() > resting);
        glow.setShimmerPaused(true);
        glow.startTransition(first, second);
        QVERIFY(glow.active());
        for (int i = 0; i < 60 && glow.active(); ++i)
            glow.advance(0.016);
        QVERIFY(!glow.active());
        glow.setStripRect(second);
        const auto landed = glow.time();
        QTest::qWait(150);
        QCOMPARE(glow.time(), landed);
        glow.setShimmerPaused(false);
        QTRY_VERIFY(glow.time() > landed);
    }

    void calendarWeeks() {
        components::CalendarGrid grid;
        grid.setProperty("locale", QLocale(u"en_US"_s));
        grid.setProperty("month", QDate(2024, 2, 1).startOfDay());
        grid.setProperty("today", QDate(2024, 2, 29).startOfDay());
        QCOMPARE(grid.todayIndex(), 32);
        const auto labels = grid.dateLabels().split(u'\n');
        QCOMPARE(labels.size(), 42);
        QCOMPARE(labels.at(grid.todayIndex()), QLocale(u"en_US"_s).toString(QDate(2024, 2, 29), QLocale::LongFormat));

        grid.setProperty("locale", QLocale(u"de_DE"_s));
        QCOMPARE(grid.todayIndex(), 31);
        grid.setProperty("today", QDate(2024, 3, 1).startOfDay());
        QCOMPARE(grid.todayIndex(), 32);
        grid.setProperty("today", QDate(2024, 3, 11).startOfDay());
        QCOMPARE(grid.todayIndex(), -1);
    }

    void iconFontReuse() {
        // The window manager icon inherits the slanted text style beside it.
        auto icon = config::FontBuilder(QFont(u"Material Symbols Rounded"_s)).size(12).fill(1);
        const auto plain = icon.build();
        QCOMPARE(icon.vaxis(u"slnt"_s, -4).build(), plain);
        QCOMPARE(plain.pointSize(), 12);
        QCOMPARE(plain.variableAxisValue("opsz"), 20.0f);
        QCOMPARE(plain.variableAxisValue("FILL"), 1.0f);

        const auto text = config::FontBuilder(QFont(u"Google Sans Flex"_s)).size(12).vaxis(u"slnt"_s, -4).build();
        QCOMPARE(text.variableAxisValue("opsz"), 12.0f);
        QCOMPARE(text.variableAxisValue("slnt"), -4.0f);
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

    void sharedWallpaperUpload() {
        QQuickWindow first;
        QQuickWindow second;
        first.show();
        second.show();
        QVERIFY(QTest::qWaitForWindowExposed(&first));
        QVERIFY(QTest::qWaitForWindowExposed(&second));

        const QString path = temp.filePath(u"wall.png"_s);
        QImage source(64, 48, QImage::Format_RGB32);
        source.fill(Qt::red);
        QVERIFY(source.save(path));

        images::CachingImageProvider provider(images::ImageCacher::FillMode::Crop);
        std::unique_ptr<QQuickImageResponse> response(provider.requestImageResponse(path, {}));
        QSignalSpy ready(response.get(), &QQuickImageResponse::finished);
        QTRY_COMPARE(ready.count(), 1);
        std::unique_ptr<QQuickTextureFactory> factory(response->textureFactory());
        QVERIFY(factory);

        // A changed source makes a second decode observable without timing the decoder.
        const QSize replacement(32, 24);
        QVERIFY(source.scaled(replacement).save(path));
        const auto upload = [&](QQuickWindow* window) {
            std::unique_ptr<QSGTexture> texture(factory->createTexture(window));
            return texture ? texture->textureSize() : QSize();
        };
        QCOMPARE(upload(&first), source.size());
        QCOMPARE(upload(&second), source.size());
        QTRY_COMPARE(upload(&second), replacement);
    }

    void backgroundPngs() {
        QImage source(2048, 1024, QImage::Format_ARGB32);
        source.fill(Qt::transparent);
        QPainter(&source).fillRect(0, 0, 1024, 1024, Qt::red);
        const QString path = temp.filePath(u"alpha.png"_s);
        QVERIFY(source.save(path));

        // More than a gallery's worth of source pixels over time. Each job must release
        // its full-resolution allocation even while earlier thumbnails are still in use.
        std::stop_source search;
        QList<QImage> previews;
        for (int i = 0; i < 40; ++i) {
            const auto preview = images::decodeImage(path, { 128, 128 }, Qt::KeepAspectRatio, search.get_token());
            QCOMPARE(preview.image.size(), QSize(128, 64));
            QCOMPARE(preview.image.pixelColor(32, 32), QColor(Qt::red));
            QCOMPARE(preview.image.pixelColor(96, 32), QColor(Qt::transparent));
            previews.append(preview.image);
        }
    }

    void firstKeyframe() {
        if (!QFileInfo::exists(QCoreApplication::applicationDirPath() + u"/caelestia-preview"_s))
            QSKIP("Optional native video preview helper was not built");

        const QString path = temp.filePath(u"first frame.mp4"_s);
        QCOMPARE(
            QProcess::execute(u"ffmpeg"_s, { u"-v"_s, u"error"_s, u"-f"_s, u"lavfi"_s, u"-i"_s,
                                               u"testsrc2=size=640x360:duration=1"_s, u"-c:v"_s, u"libx264"_s, path }),
            0);

        // Compare with ffmpeg, then hide it to ensure the native decoder can produce the same frame.
        QProcess ffmpeg;
        ffmpeg.start(
            u"ffmpeg"_s, { u"-v"_s, u"error"_s, u"-i"_s, path, u"-frames:v"_s, u"1"_s, u"-vf"_s,
                             u"scale=281:158:flags=area"_s, u"-f"_s, u"image2pipe"_s, u"-c:v"_s, u"bmp"_s, u"-"_s });
        QVERIFY(ffmpeg.waitForFinished());
        const auto expected = QImage::fromData(ffmpeg.readAllStandardOutput(), "BMP");
        QCOMPARE(expected.size(), QSize(281, 158));
        const auto original = qgetenv("PATH");
        qputenv("PATH", temp.path().toUtf8());
        const auto frame = images::decodeImage(path, { 280, 158 }, Qt::KeepAspectRatioByExpanding);
        qputenv("PATH", original);
        QCOMPARE(frame.image, expected);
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

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    qputenv("QT_QUICK_BACKEND", "software");
    QGuiApplication app(argc, argv);
    Performance tests;
    return QTest::qExec(&tests, argc, argv);
}

#include "performance.moc"
