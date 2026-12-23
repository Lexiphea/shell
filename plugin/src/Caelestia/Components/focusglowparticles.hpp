#pragma once

#include <qcolor.h>
#include <qelapsedtimer.h>
#include <qobject.h>
#include <qpoint.h>
#include <qqmlintegration.h>
#include <qquickitem.h>
#include <qrect.h>
#include <qtimer.h>

#include <cstdint>
#include <vector>

namespace caelestia::shell::components {

class FocusGlowParticles : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QColor ink READ ink WRITE setInk NOTIFY inkChanged)
    Q_PROPERTY(qreal cell READ cell WRITE setCell NOTIFY cellChanged)
    Q_PROPERTY(qreal dotSize READ dotSize WRITE setDotSize NOTIFY dotSizeChanged)
    Q_PROPERTY(qreal corner READ corner WRITE setCorner NOTIFY cornerChanged)
    Q_PROPERTY(qreal falloff READ falloff WRITE setFalloff NOTIFY falloffChanged)
    Q_PROPERTY(qreal reach READ reach WRITE setReach NOTIFY reachChanged)
    Q_PROPERTY(QRectF stripRect READ stripRect WRITE setStripRect NOTIFY stripRectChanged)
    Q_PROPERTY(qreal gain READ gain WRITE setGain NOTIFY gainChanged)
    Q_PROPERTY(bool shimmerPaused READ shimmerPaused WRITE setShimmerPaused NOTIFY shimmerPausedChanged)
    Q_PROPERTY(qreal time READ time WRITE setTime NOTIFY timeChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(qreal targetTime READ targetTime NOTIFY targetTimeChanged)

public:
    explicit FocusGlowParticles(QQuickItem* parent = nullptr);

    Q_INVOKABLE void startTransition(const QRectF& fromRect, const QRectF& toRect, qreal currentTime = -1.0,
        const QPointF& scrollDelta = QPointF(0.0, 0.0), qreal durationSec = 0.34);
    Q_INVOKABLE void advance(qreal dt);
    Q_INVOKABLE void clear();

    [[nodiscard]] QColor ink() const;
    void setInk(const QColor& color);

    [[nodiscard]] qreal cell() const;
    void setCell(qreal cell);

    [[nodiscard]] qreal dotSize() const;
    void setDotSize(qreal dotSize);

    [[nodiscard]] qreal corner() const;
    void setCorner(qreal corner);

    [[nodiscard]] qreal falloff() const;
    void setFalloff(qreal falloff);

    [[nodiscard]] qreal reach() const;
    void setReach(qreal reach);

    [[nodiscard]] QRectF stripRect() const;
    void setStripRect(const QRectF& rect);

    [[nodiscard]] qreal gain() const;
    void setGain(qreal gain);

    [[nodiscard]] bool shimmerPaused() const;
    void setShimmerPaused(bool paused);

    [[nodiscard]] qreal time() const;
    void setTime(qreal time);

    [[nodiscard]] bool active() const;
    [[nodiscard]] qreal targetTime() const;

signals:
    void inkChanged();
    void cellChanged();
    void dotSizeChanged();
    void cornerChanged();
    void falloffChanged();
    void reachChanged();
    void stripRectChanged();
    void gainChanged();
    void shimmerPausedChanged();
    void timeChanged();
    void activeChanged();
    void targetTimeChanged();
    void finished();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData& value) override;

private:
    struct DotVertex {
        float x;
        float y;
        float alpha;
    };

    static_assert(sizeof(DotVertex) == 12);

    struct RingPointVertex {
        float x;
        float y;
        float s;
        float d;
        float edgeTaper;
        float order;
    };

    static_assert(sizeof(RingPointVertex) == 24);

    struct FlightVertex {
        float startX;
        float startY;
        float dx;
        float dy;
        float arcOffsetX;
        float arcOffsetY;
        float delay;
        float invDuration;
        float fadeMode;
        float initCarryVx;
        float initCarryVy;
        float scrollVecX;
        float scrollVecY;
    };

    static_assert(sizeof(FlightVertex) == 52);

    enum FadeMode : std::uint8_t {
        FadeNone = 0,
        FadeIn = 1,
        FadeOut = 2,
    };

    // Read-only during advance(): position and alpha are closed-form functions of m_elapsed (zero dirty cache lines)
    struct Particle {
        float startX = 0.0f;
        float startY = 0.0f;
        float dx = 0.0f;
        float dy = 0.0f;
        float arcOffsetX = 0.0f;
        float arcOffsetY = 0.0f;
        float delay = 0.0f;
        float invDuration = 3.3333333f;
        uint32_t fadeMode = FadeNone;
    };

    static_assert(sizeof(Particle) == 36);

    struct ParticleExtras {
        float initCarryVx = 0.0f;
        float initCarryVy = 0.0f;
        float scrollVecX = 0.0f;
        float scrollVecY = 0.0f;
    };

    struct SampledDot {
        float x;
        float y;
        float u;
        float nx;
        float ny;
    };

    struct SourceEntry {
        float x;
        float y;
        float vx;
        float vy;
        float mappedU;
        float sideBias;
        float edgeCenter;
    };

    struct ParticleMetrics {
        float travel;
        float dNear;
        float edgeCenter;
    };

    void sampleRingCells(const QRectF& rect, double time, std::vector<SampledDot>& dots) const;
    void buildRingPointCells(float viewW, float viewH, std::vector<RingPointVertex>& out) const;
    void prepareRingPointCells();
    void buildFlightVertices();
    void stageParticlesAt(float elapsedF);
    void setActive(bool active);
    void setTargetTime(qreal t);
    void syncShimmerTimer();

    QColor m_ink = QColor::fromRgb(0xee, 0xea, 0xe2);
    qreal m_cell = 2.0;
    qreal m_dotSize = 1.0;
    qreal m_corner = 4.0;
    qreal m_falloff = 3.8;
    qreal m_reach = 15.0;
    QRectF m_stripRect;
    qreal m_gain = 0.0;
    double m_time = 0.0;

    QTimer m_shimmerTimer;
    QElapsedTimer m_shimmerClock;
    bool m_shimmerPaused = false;
    bool m_active = false;
    bool m_firstTick = false;
    bool m_hasCarry = false;
    bool m_hasScroll = false;
    bool m_inkDirty = true;
    bool m_ringGeomDirty = true;
    bool m_ringPointsCellsDirty = true;
    bool m_ringPointsUploadDirty = true;
    bool m_flightVerticesDirty = false;
    bool m_flightUploadDirty = false;
    bool m_stageDirty = false;
    int m_ringSettledTicks = 0;
    int m_lastVertexDots = 0;
    qreal m_targetTime = 0.0;
    double m_elapsed = 0.0;
    double m_maxEnd = 0.0;
    double m_flowSeed = 0.0;
    float m_scrollKickX = 0.0f;
    float m_scrollKickY = 0.0f;
    float m_scrollMag = 0.0f;

    std::vector<Particle> m_particles;
    // Cold per-particle data only accessed on redirected or scroll-kick flights
    std::vector<ParticleExtras> m_extras;
    // Pre-staged visible vertices packed during advance() for the dotSize > 1 CPU quad fallback
    std::vector<DotVertex> m_stagedDots;
    // Static per-flight VBO payload uploaded once per startTransition() for GPU-driven dotSize <= 1 flight
    std::vector<FlightVertex> m_flightVertices;
    // Cached static cell vertices for vertex-evaluated DrawPoints resting ring
    std::vector<RingPointVertex> m_ringPointCells;
    // Reusable scratch buffers so steady-state focus switches perform zero heap allocations
    std::vector<SampledDot> m_targetDots;
    std::vector<SampledDot> m_fromDots;
    std::vector<SourceEntry> m_sources;
    std::vector<Particle> m_nextParticles;
    std::vector<ParticleExtras> m_nextExtras;
    std::vector<ParticleMetrics> m_metrics;
};

} // namespace caelestia::shell::components
