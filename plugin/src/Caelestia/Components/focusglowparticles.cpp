#include "focusglowparticles.hpp"

#include <qsggeometry.h>
#include <qsgmaterial.h>
#include <qsgmaterialshader.h>
#include <qsgnode.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <numeric>

namespace caelestia::shell::components {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct DotVertex {
    float x;
    float y;
    float alpha;
};

static_assert(sizeof(DotVertex) == 12);

const QSGGeometry::AttributeSet& dotAttributes() {
    static const QSGGeometry::Attribute kAttrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 1, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet kSet = { 2, sizeof(DotVertex), kAttrs };
    return kSet;
}

// Matches std140 layout in focusglowparticles.vert/.frag starting at byte offset 68 (after qt_Matrix + qt_Opacity)
struct ParticleUniforms {
    float pad[3];
    float ink[4];
};

static_assert(sizeof(ParticleUniforms) == 28);

void writePremulColor(const QColor& c, float out[4]) {
    const auto a = static_cast<float>(c.alphaF());
    out[0] = static_cast<float>(c.redF()) * a;
    out[1] = static_cast<float>(c.greenF()) * a;
    out[2] = static_cast<float>(c.blueF()) * a;
    out[3] = a;
}

class ParticleMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType sType;
        return &sType;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        const auto c =
            std::memcmp(&uniforms, &static_cast<const ParticleMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    ParticleUniforms uniforms{};
};

class ParticleShader : public QSGMaterialShader {
public:
    ParticleShader() {
        setShaderFileName(VertexStage, u":/shaders/focusglowparticles.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/shaders/focusglowparticles.frag.qsb"_s);
    }

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override {
        QByteArray* const buf = state.uniformData();
        Q_ASSERT(buf->size() >= 96);

        bool changed = false;
        if (state.isMatrixDirty()) {
            std::memcpy(buf->data(), state.combinedMatrix().constData(), 64);
            changed = true;
        }
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(buf->data() + 64, &opacity, 4);
            changed = true;
        }
        const auto& u = static_cast<ParticleMaterial*>(newMaterial)->uniforms;
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(ParticleUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(ParticleUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* ParticleMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new ParticleShader;
}

inline double fract(double x) {
    return x - std::floor(x);
}

inline float hash01(int i, int salt) {
    const double v = std::sin(static_cast<double>(i) * 12.9898 + static_cast<double>(salt) * 78.233) * 43758.5453;
    return static_cast<float>(fract(v));
}

// Signed distance from (px, py) to a rounded rect centred on the origin (identical to focusglowring.frag)
inline double outsideSdf(double px, double py, double hw, double hh, double r) {
    const double qx = std::abs(px) - hw + r;
    const double qy = std::abs(py) - hh + r;
    const double mx = std::max(qx, 0.0);
    const double my = std::max(qy, 0.0);
    return std::hypot(mx, my) + std::min(std::max(qx, qy), 0.0) - r;
}

// Clockwise distance along rect perimeter from top-left (identical to focusglowring.frag)
inline double alongPerimeter(double px, double py, double w, double h) {
    const double cx = std::clamp(px, 0.0, w);
    const double cy = std::clamp(py, 0.0, h);
    const double u = cy;
    const double r = w - cx;
    const double d = h - cy;
    const double l = cx;
    if (u <= r && u <= d && u <= l)
        return cx;
    if (r <= d && r <= l)
        return w + cy;
    if (d <= l)
        return 2.0 * w + h - cx;
    return 2.0 * (w + h) - cy;
}

inline double smoothstep(double edge0, double edge1, double x) {
    const double t = std::clamp((x - edge0) / (edge1 - edge0), 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// Identical shimmer formula to focusglowring.frag so takeoff and landing match pixel-for-pixel
inline double evalShimmer(double cx, double cy, const QRectF& rect, double time, double baseFalloff, double corner) {
    const double w = rect.width();
    const double h = rect.height();
    if (w <= 0.0 || h <= 0.0)
        return 0.0;
    const double hw = w * 0.5;
    const double hh = h * 0.5;
    const double d = outsideSdf(cx - (rect.x() + hw), cy - (rect.y() + hh), hw, hh, corner);
    if (d < 0.0 || d > 14.5)
        return 0.0;
    const double s = alongPerimeter(cx - rect.x(), cy - rect.y(), w, h);
    const double w1 = std::sin(s * 0.015 - time * 2.3);
    const double w2 = std::sin(s * 0.041 + time * 1.5);
    const double w3 = std::sin(s * 0.089 - time * 3.1);
    const double crest = std::clamp(0.45 + 0.30 * w1 + 0.20 * w2 + 0.10 * w3, 0.0, 1.0);
    const double f = baseFalloff * (0.72 + 0.52 * crest);
    const double edgeTaper = smoothstep(14.5, 9.5, d);
    return (0.16 + 0.84 * crest) * std::exp(-d / f) * edgeTaper;
}

// Broad, silky divergence-free 2D curl vector (long spatial wavelength so particles flow in sweeping curves, not squiggles)
inline void evalCurl(double x, double y, double t, double seed, float& outX, float& outY) {
    const double kx1 = 0.0028;
    const double ky1 = 0.0031;
    const double a1 = x * kx1 + t * 1.4 + seed;
    const double b1 = y * ky1 - t * 1.1 + seed * 1.7;
    double vx = -std::sin(a1) * std::sin(b1);
    double vy = -std::cos(a1) * std::cos(b1);

    const double k2 = 0.0056;
    const double a2 = (x - y) * k2 + t * 1.8 + seed * 2.3;
    const double b2 = (x + y) * k2 * 0.85 - t * 1.5 + seed * 0.9;
    vx += 0.35 * (-std::cos(a2) * std::cos(b2) - std::sin(a2) * std::sin(b2));
    vy += 0.35 * (-std::cos(a2) * std::cos(b2) + std::sin(a2) * std::sin(b2));

    outX = static_cast<float>(vx);
    outY = static_cast<float>(vy);
}

inline double distToRect(double x, double y, const QRectF& r) {
    const double cx = std::clamp(x, r.left(), r.right());
    const double cy = std::clamp(y, r.top(), r.bottom());
    return std::hypot(x - cx, y - cy);
}

} // namespace

FocusGlowParticles::FocusGlowParticles(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

QVector<FocusGlowParticles::SampledDot> FocusGlowParticles::sampleRingCells(const QRectF& rect, double time) const {
    QVector<SampledDot> dots;
    if (rect.width() <= 0.0 || rect.height() <= 0.0)
        return dots;

    const double cell = std::max(m_cell, 1.0);
    const double reach = std::max(m_reach, cell);
    const double corner = m_corner;
    const double falloff = std::max(m_falloff, 1.0);
    const double perim = std::max(2.0 * (rect.width() + rect.height()), 1.0);

    // Do not clamp to this monitor's bounds so cross-monitor flights can sample source/target rings on the adjacent monitor
    const int minGx = static_cast<int>(std::floor((rect.left() - reach) / cell));
    const int maxGx = static_cast<int>(std::floor((rect.right() + reach) / cell));
    const int minGy = static_cast<int>(std::floor((rect.top() - reach) / cell));
    const int maxGy = static_cast<int>(std::floor((rect.bottom() + reach) / cell));

    if (minGx > maxGx || minGy > maxGy)
        return dots;

    // Integer cell split lines so the 4 strips cover the rounded corners with zero overlap
    const int innerMinGx = static_cast<int>(std::floor((rect.left() + corner) / cell)) + 1;
    const int innerMaxGx = static_cast<int>(std::floor((rect.right() - corner) / cell)) - 1;
    const int innerMinGy = static_cast<int>(std::floor((rect.top() + corner) / cell)) + 1;
    const int innerMaxGy = static_cast<int>(std::floor((rect.bottom() - corner) / cell)) - 1;

    dots.reserve(3200);

    auto testCell = [&](int gx, int gy) {
        const double cx = (static_cast<double>(gx) + 0.5) * cell;
        const double cy = (static_cast<double>(gy) + 0.5) * cell;
        const double tone = evalShimmer(cx, cy, rect, time, falloff, corner);
        if (tone <= 0.03)
            return;
        const double order =
            fract(static_cast<double>(gx) * 0.7548776662 + static_cast<double>(gy) * 0.5698402910) * 0.94 + 0.03;
        if (tone > order) {
            const double s = alongPerimeter(cx - rect.x(), cy - rect.y(), rect.width(), rect.height());
            const float nx = static_cast<float>(std::clamp((cx - rect.x()) / rect.width(), 0.0, 1.0));
            const float ny = static_cast<float>(std::clamp((cy - rect.y()) / rect.height(), 0.0, 1.0));
            dots.push_back(
                SampledDot{
                    static_cast<float>(gx * cell),
                    static_cast<float>(gy * cell),
                    static_cast<float>(s / perim),
                    nx,
                    ny,
                }
            );
        }
    };

    for (int gy = minGy; gy <= maxGy; ++gy) {
        const bool inVertMid = (gy >= innerMinGy && gy <= innerMaxGy && innerMinGx <= innerMaxGx);
        if (!inVertMid) {
            for (int gx = minGx; gx <= maxGx; ++gx)
                testCell(gx, gy);
        } else {
            const int leftEnd = std::min(maxGx, innerMinGx - 1);
            for (int gx = minGx; gx <= leftEnd; ++gx)
                testCell(gx, gy);
            const int rightStart = std::max(minGx, innerMaxGx + 1);
            for (int gx = rightStart; gx <= maxGx; ++gx)
                testCell(gx, gy);
        }
    }

    return dots;
}

void FocusGlowParticles::startTransition(
    const QRectF& fromRect,
    const QRectF& toRect,
    qreal currentTime,
    const QPointF& scrollDelta,
    qreal durationSec
) {
    if (toRect.width() <= 0.0 || toRect.height() <= 0.0) {
        clear();
        return;
    }

    const double dur = std::clamp(static_cast<double>(durationSec), 0.12, 1.5);
    const double targetT = static_cast<double>(currentTime) + dur;
    setTargetTime(targetT);

    auto targetDots = sampleRingCells(toRect, targetT);
    if (targetDots.isEmpty()) {
        clear();
        return;
    }

    // Sort target dots clockwise around the destination perimeter
    std::sort(targetDots.begin(), targetDots.end(), [](const SampledDot& a, const SampledDot& b) {
        return a.u < b.u;
    });

    // Determine separation axes between source and target (for facing-edge pairing without inside-out funneling)
    const bool hasFrom = fromRect.width() > 0.0 && fromRect.height() > 0.0;
    const bool apartX = hasFrom && (fromRect.right() <= toRect.left() + 36.0 || toRect.right() <= fromRect.left() + 36.0);
    const bool apartY = hasFrom && (fromRect.bottom() <= toRect.top() + 36.0 || toRect.bottom() <= fromRect.top() + 36.0);

    // Build source particle pool: either live mid-flight particles (seamless redirect!) or exact cells of fromRect
    struct SourceEntry {
        float x;
        float y;
        float vx;
        float vy;
        float mappedU;
        float sideBias;
        float edgeCenter;
        bool fadingIn;
    };

    QVector<SourceEntry> sources;
    const double toPerim = std::max(2.0 * (toRect.width() + toRect.height()), 1.0);

    if (m_active && !m_particles.isEmpty()) {
        sources.reserve(m_particles.size());
        for (const auto& p : std::as_const(m_particles)) {
            if (p.fadingOut && p.alpha < 0.15f)
                continue;
            const double px = static_cast<double>(p.x);
            const double py = static_cast<double>(p.y);
            const double s = alongPerimeter(px - toRect.x(), py - toRect.y(), toRect.width(), toRect.height());
            const float ny = static_cast<float>(std::clamp((py - toRect.y()) / toRect.height(), 0.0, 1.0));
            sources.push_back(SourceEntry{ p.x, p.y, p.carryVx, p.carryVy, static_cast<float>(s / toPerim), ny - 0.5f, p.edgeCenter, false });
        }
    } else if (hasFrom) {
        const auto fromDots = sampleRingCells(fromRect, static_cast<double>(currentTime));
        sources.reserve(fromDots.size());
        for (const auto& d : fromDots) {
            const double dnx = static_cast<double>(apartX ? (1.0f - d.nx) : d.nx);
            const double dny = static_cast<double>(apartY ? (1.0f - d.ny) : d.ny);
            const double mappedS = alongPerimeter(dnx * toRect.width(), dny * toRect.height(), toRect.width(), toRect.height());
            const float edgeMidX = 1.0f - std::abs(2.0f * d.nx - 1.0f);
            const float edgeMidY = 1.0f - std::abs(2.0f * d.ny - 1.0f);
            const float ec = std::max(edgeMidX, edgeMidY);
            sources.push_back(SourceEntry{ d.x, d.y, 0.0f, 0.0f, static_cast<float>(mappedS / toPerim), d.ny - 0.5f, ec, false });
        }
    }

    if (sources.isEmpty()) {
        clear();
        return;
    }

    std::sort(sources.begin(), sources.end(), [](const SourceEntry& a, const SourceEntry& b) {
        return a.mappedU < b.mappedU;
    });

    // Scroll impulse: when Hyprland's scrolling layout slides the old window out of the same slot, give the flock
    // a clean, cohesive sweeping arc in the scroll direction before curling onto the new window
    const double rawScrollMag = std::hypot(scrollDelta.x(), scrollDelta.y());
    const double maxKick = std::max(width(), 1200.0) * 0.26;
    if (rawScrollMag > 16.0) {
        const double kickScale = std::min(rawScrollMag * 0.32, maxKick) / rawScrollMag;
        m_scrollKickX = static_cast<float>(scrollDelta.x() * kickScale);
        m_scrollKickY = static_cast<float>(scrollDelta.y() * kickScale);
        m_scrollMag = static_cast<float>(std::hypot(m_scrollKickX, m_scrollKickY));
    } else {
        m_scrollKickX = 0.0f;
        m_scrollKickY = 0.0f;
        m_scrollMag = 0.0f;
    }

    // Measure distance range from sources to destination rect for crisp near-edge-first wavefront timing
    double maxDistToTarget = 1.0;
    double maxTravel = 1.0;
    const int nTarget = static_cast<int>(targetDots.size());
    const int nSource = static_cast<int>(sources.size());

    QVector<Particle> next;
    next.reserve(std::max(nTarget, nSource));

    // Pair every target dot with a source dot via monotone perimeter correspondence
    for (int i = 0; i < nTarget; ++i) {
        const int si = (nTarget > 1)
            ? static_cast<int>(std::llround(static_cast<double>(i) * (nSource - 1) / (nTarget - 1)))
            : 0;
        const auto& src = sources[std::clamp(si, 0, nSource - 1)];
        const auto& dst = targetDots[i];

        Particle p;
        p.x = src.x;
        p.y = src.y;
        p.prevX = src.x;
        p.prevY = src.y;
        p.startX = src.x;
        p.startY = src.y;
        p.targetX = dst.x;
        p.targetY = dst.y;
        p.carryVx = std::clamp(src.vx, -1800.0f, 1800.0f);
        p.carryVy = std::clamp(src.vy, -1800.0f, 1800.0f);
        const float angle = hash01(i, 1) * static_cast<float>(2.0 * kPi);
        const float rad = 0.25f + 0.75f * hash01(i, 2);
        p.scatterX = std::cos(angle) * rad;
        p.scatterY = std::sin(angle) * rad;
        // Precompute a smooth, static coherent curve vector at the path midpoint so dots flow smoothly without shaking
        evalCurl(
            0.5 * static_cast<double>(src.x + dst.x),
            0.5 * static_cast<double>(src.y + dst.y),
            m_flowSeed * 0.3,
            m_flowSeed,
            p.arcX,
            p.arcY
        );
        p.scrollSpread = hash01(i, 3);
        p.sideBias = src.sideBias;
        p.edgeCenter = src.edgeCenter;
        p.fadingIn = (nTarget > nSource && (i % std::max(1, nTarget / std::max(1, nTarget - nSource))) == 0);
        p.alpha = p.fadingIn ? 0.0f : 1.0f;

        const double dNear = distToRect(static_cast<double>(src.x), static_cast<double>(src.y), toRect);
        const double tr = std::hypot(static_cast<double>(dst.x - src.x), static_cast<double>(dst.y - src.y));
        maxDistToTarget = std::max(maxDistToTarget, dNear);
        maxTravel = std::max(maxTravel, tr);
        next.push_back(p);
    }

    // Keep excess source dots briefly fading out as they begin moving so takeoff never drops dots abruptly
    if (nSource > nTarget) {
        const int excess = nSource - nTarget;
        const int step = std::max(1, nSource / excess);
        for (int i = 0; i < nSource && next.size() < nTarget + std::min(excess, 600); i += step) {
            const auto& src = sources[i];
            const int ti = std::clamp(
                static_cast<int>(std::llround(static_cast<double>(i) * (nTarget - 1) / std::max(1, nSource - 1))),
                0,
                nTarget - 1
            );
            const auto& dst = targetDots[ti];
            Particle p;
            p.x = src.x;
            p.y = src.y;
            p.prevX = src.x;
            p.prevY = src.y;
            p.startX = src.x;
            p.startY = src.y;
            p.targetX = dst.x;
            p.targetY = dst.y;
            p.carryVx = std::clamp(src.vx, -1800.0f, 1800.0f);
            p.carryVy = std::clamp(src.vy, -1800.0f, 1800.0f);
            const float angle = hash01(i + 4096, 1) * static_cast<float>(2.0 * kPi);
            p.scatterX = std::cos(angle);
            p.scatterY = std::sin(angle);
            evalCurl(
                0.5 * static_cast<double>(src.x + dst.x),
                0.5 * static_cast<double>(src.y + dst.y),
                m_flowSeed * 0.3,
                m_flowSeed,
                p.arcX,
                p.arcY
            );
            p.scrollSpread = hash01(i + 4096, 3);
            p.sideBias = src.sideBias;
            p.edgeCenter = src.edgeCenter;
            p.fadingOut = true;
            p.alpha = 1.0f;
            next.push_back(p);
        }
    }

    // Assign wavefront launch delays & per-particle durations so everything lands crisply within dur
    const bool scrollWave = m_scrollMag > 24.0f;
    const float scrollDirX = scrollWave ? (m_scrollKickX / m_scrollMag) : 0.0f;
    const float scrollDirY = scrollWave ? (m_scrollKickY / m_scrollMag) : 0.0f;

    double minProj = 1e9;
    double maxProj = -1e9;
    if (scrollWave) {
        for (const auto& p : std::as_const(next)) {
            const double proj =
                static_cast<double>(p.startX) * static_cast<double>(scrollDirX) +
                static_cast<double>(p.startY) * static_cast<double>(scrollDirY);
            minProj = std::min(minProj, proj);
            maxProj = std::max(maxProj, proj);
        }
    }
    const double projSpan = std::max(maxProj - minProj, 1.0);

    m_maxEnd = 0.0;
    for (int i = 0; i < next.size(); ++i) {
        auto& p = next[i];
        const double tr = std::hypot(static_cast<double>(p.targetX - p.startX), static_cast<double>(p.targetY - p.startY));
        const double dNear = distToRect(static_cast<double>(p.startX), static_cast<double>(p.startY), toRect);
        const double jitter = static_cast<double>(hash01(i, 4));

        double waveNorm = 0.0;
        if (scrollWave && maxDistToTarget < 120.0) {
            const double proj =
                static_cast<double>(p.startX) * static_cast<double>(scrollDirX) +
                static_cast<double>(p.startY) * static_cast<double>(scrollDirY);
            waveNorm = std::clamp((proj - minProj) / projSpan, 0.0, 1.0);
        } else {
            waveNorm = std::clamp(dNear / maxDistToTarget, 0.0, 1.0);
        }

        // Gentle parabolic bow along the far edge + organic dispersion stagger so the border breaks up and rearranges
        const double centerBow = (waveNorm > 0.55) ? static_cast<double>(p.edgeCenter) : 0.0;
        const double delay = dur * (0.24 * waveNorm + 0.06 * centerBow + 0.055 * jitter);
        const double distFrac = std::clamp(tr / maxTravel, 0.0, 1.0);
        const double durJitter = 0.90 + 0.20 * static_cast<double>(hash01(i, 5));
        const double minFlight = dur * (scrollWave ? 0.62 : 0.44);
        const double maxFlight = std::max(dur - delay, 0.10);
        const double baseFlight = minFlight + (maxFlight - minFlight) * (0.30 + 0.70 * distFrac);
        const double flight = std::clamp(baseFlight * durJitter, 0.10, maxFlight);

        p.delay = static_cast<float>(delay);
        p.duration = static_cast<float>(flight);
        m_maxEnd = std::max(m_maxEnd, delay + flight);
    }

    m_particles = std::move(next);
    m_elapsed = 0.0;
    m_firstTick = true;
    m_flowSeed = std::fmod(m_flowSeed + 2.399963229728653, 628.31853);
    setActive(true);
    update();
}

void FocusGlowParticles::advance(qreal dt) {
    if (!m_active)
        return;

    // Avoid a huge first-frame jump when FrameAnimation wakes from idle
    const double step = m_firstTick ? std::min(static_cast<double>(dt), 0.012) : std::clamp(static_cast<double>(dt), 0.001, 0.04);
    m_firstTick = false;
    m_elapsed += step;

    const float perpX = m_scrollMag > 1.0f ? (-m_scrollKickY / m_scrollMag) : 0.0f;
    const float perpY = m_scrollMag > 1.0f ? (m_scrollKickX / m_scrollMag) : 0.0f;

    for (auto& p : m_particles) {
        p.prevX = p.x;
        p.prevY = p.y;

        const double localT = m_elapsed - static_cast<double>(p.delay);
        if (localT <= 0.0) {
            if (p.fadingIn)
                p.alpha = std::min(1.0f, p.alpha + static_cast<float>(step / 0.05));
            continue;
        }

        const double u = std::clamp(localT / static_cast<double>(p.duration), 0.0, 1.0);
        // Ease-out quint: immediate fast burst from old border with silky, zero-shake lock-in on the new window
        const double inv = 1.0 - u;
        const double ease = 1.0 - inv * inv * inv * inv * inv;

        const float dx = p.targetX - p.startX;
        const float dy = p.targetY - p.startY;
        const float travel = std::hypot(dx, dy);

        float x = p.startX + dx * static_cast<float>(ease);
        float y = p.startY + dy * static_cast<float>(ease);

        // Preserve gentle mid-flight momentum if redirected (e.g. rapid mouse pass-through across windows)
        if (p.carryVx != 0.0f || p.carryVy != 0.0f) {
            const float mEnv = static_cast<float>(u * inv * inv * 0.07);
            x += p.carryVx * mEnv;
            y += p.carryVy * mEnv;
        }

        // Couple dispersion and arc strictly to spatial progress `ease` (NOT raw `u`), so particles disperse
        // cleanly mid-flight and converge smoothly onto the new window with zero shaking on arrival
        const float spatialEnv = static_cast<float>(std::sin(kPi * ease));

        // Scroll-ride sweeping arc when Hyprland's scrolling layout shifted the previous window
        if (m_scrollMag > 1.0f) {
            const float sEnv = static_cast<float>(std::sin(kPi * std::pow(u, 0.55)));
            const float reach = 0.80f + 0.35f * p.scrollSpread;
            x += m_scrollKickX * sEnv * reach;
            y += m_scrollKickY * sEnv * reach;
            const float pinch = -p.sideBias * m_scrollMag * 0.28f * sEnv;
            x += perpX * pinch;
            y += perpY * pinch;
        }

        // Smooth static arc + organic dispersion mid-flight (zero time-oscillation = zero shaking)
        if (spatialEnv > 0.0001f) {
            const float arcAmp = std::clamp(travel * 0.055f + m_scrollMag * 0.045f, 6.0f, 44.0f);
            const float scatterAmp = std::clamp(travel * 0.042f + m_scrollMag * 0.035f, 5.0f, 36.0f);
            x += (p.arcX * arcAmp + p.scatterX * scatterAmp) * spatialEnv;
            y += (p.arcY * arcAmp + p.scatterY * scatterAmp) * spatialEnv;
        }

        p.x = x;
        p.y = y;
        p.carryVx = (p.x - p.prevX) / static_cast<float>(step);
        p.carryVy = (p.y - p.prevY) / static_cast<float>(step);

        if (p.fadingIn)
            p.alpha = std::min(1.0f, p.alpha + static_cast<float>(step / 0.07));
        if (p.fadingOut)
            p.alpha = std::max(0.0f, static_cast<float>(1.0 - u * 1.8));
    }

    if (m_elapsed >= m_maxEnd) {
        setActive(false);
        m_particles.clear();
        update();
        emit finished();
        return;
    }

    update();
}

void FocusGlowParticles::clear() {
    const bool had = m_active || !m_particles.isEmpty();
    m_particles.clear();
    m_elapsed = 0.0;
    m_maxEnd = 0.0;
    setActive(false);
    if (had)
        update();
}

QSGNode* FocusGlowParticles::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode;
        auto* geom = new QSGGeometry(dotAttributes(), 0);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        geom->setVertexDataPattern(QSGGeometry::StreamPattern);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new ParticleMaterial;
        mat->setFlag(QSGMaterial::Blending);
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    auto* mat = static_cast<ParticleMaterial*>(node->material());
    mat->uniforms.pad[0] = 0.0f;
    mat->uniforms.pad[1] = 0.0f;
    mat->uniforms.pad[2] = 0.0f;
    writePremulColor(m_ink, mat->uniforms.ink);
    node->markDirty(QSGNode::DirtyMaterial);

    auto* geom = node->geometry();
    if (!m_active || m_particles.isEmpty()) {
        if (geom->vertexCount() != 0) {
            geom->allocate(0);
            geom->markVertexDataDirty();
            node->markDirty(QSGNode::DirtyGeometry);
        }
        return node;
    }

    const float sz = static_cast<float>(m_dotSize);
    const float viewW = static_cast<float>(width());
    const float viewH = static_cast<float>(height());

    int visibleCount = 0;
    for (const auto& p : std::as_const(m_particles)) {
        if (p.alpha <= 0.01f)
            continue;
        if (viewW > 0.0f && viewH > 0.0f && (p.x + sz < 0.0f || p.y + sz < 0.0f || p.x > viewW || p.y > viewH))
            continue;
        ++visibleCount;
    }

    geom->allocate(visibleCount * 6);
    auto* v = static_cast<DotVertex*>(geom->vertexData());

    for (const auto& p : std::as_const(m_particles)) {
        if (p.alpha <= 0.01f)
            continue;
        if (viewW > 0.0f && viewH > 0.0f && (p.x + sz < 0.0f || p.y + sz < 0.0f || p.x > viewW || p.y > viewH))
            continue;
        // Snap to integer pixels so flying dots stay razor-sharp like the resting dither grid
        const float x0 = std::floor(p.x);
        const float y0 = std::floor(p.y);
        const float x1 = x0 + sz;
        const float y1 = y0 + sz;
        const float a = p.alpha;

        *v++ = DotVertex{ x0, y0, a };
        *v++ = DotVertex{ x1, y0, a };
        *v++ = DotVertex{ x0, y1, a };

        *v++ = DotVertex{ x1, y0, a };
        *v++ = DotVertex{ x1, y1, a };
        *v++ = DotVertex{ x0, y1, a };
    }

    geom->markVertexDataDirty();
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

QColor FocusGlowParticles::ink() const {
    return m_ink;
}

void FocusGlowParticles::setInk(const QColor& color) {
    if (m_ink == color)
        return;
    m_ink = color;
    emit inkChanged();
    update();
}

qreal FocusGlowParticles::cell() const {
    return m_cell;
}

void FocusGlowParticles::setCell(qreal cell) {
    if (qFuzzyCompare(m_cell, cell))
        return;
    m_cell = cell;
    emit cellChanged();
}

qreal FocusGlowParticles::dotSize() const {
    return m_dotSize;
}

void FocusGlowParticles::setDotSize(qreal dotSize) {
    if (qFuzzyCompare(m_dotSize, dotSize))
        return;
    m_dotSize = dotSize;
    emit dotSizeChanged();
    update();
}

qreal FocusGlowParticles::corner() const {
    return m_corner;
}

void FocusGlowParticles::setCorner(qreal corner) {
    if (qFuzzyCompare(m_corner, corner))
        return;
    m_corner = corner;
    emit cornerChanged();
}

qreal FocusGlowParticles::falloff() const {
    return m_falloff;
}

void FocusGlowParticles::setFalloff(qreal falloff) {
    if (qFuzzyCompare(m_falloff, falloff))
        return;
    m_falloff = falloff;
    emit falloffChanged();
}

qreal FocusGlowParticles::reach() const {
    return m_reach;
}

void FocusGlowParticles::setReach(qreal reach) {
    if (qFuzzyCompare(m_reach, reach))
        return;
    m_reach = reach;
    emit reachChanged();
}

bool FocusGlowParticles::active() const {
    return m_active;
}

void FocusGlowParticles::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
}

qreal FocusGlowParticles::targetTime() const {
    return m_targetTime;
}

void FocusGlowParticles::setTargetTime(qreal t) {
    if (qFuzzyCompare(m_targetTime, t))
        return;
    m_targetTime = t;
    emit targetTimeChanged();
}

} // namespace caelestia::shell::components
