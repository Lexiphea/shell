#include "focusglowparticles.hpp"

#include <qsggeometry.h>
#include <qsgmaterial.h>
#include <qsgmaterialshader.h>
#include <qsgnode.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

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
        const auto c = std::memcmp(&uniforms, &static_cast<const ParticleMaterial*>(other)->uniforms, sizeof(uniforms));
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

// Fast deterministic integer hash in [0, 1) (replaces slow std::sin hashing)
inline float hash01(int i, int salt) {
    uint32_t h = static_cast<uint32_t>(i) * 0x9e3779b1u ^ static_cast<uint32_t>(salt) * 0x85ebca6bu;
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return static_cast<float>(h >> 8) * (1.0f / 16777216.0f);
}

// Fast sin(pi * x) for x in [0, 1]: exact at 0, 0.5, 1; max error < 0.0011
inline float fastSinPi(float x) {
    const float p = 4.0f * x * (1.0f - x);
    return p * (0.775f + 0.225f * p);
}

// Signed distance from (px, py) to a rounded rect centred on the origin (identical to focusglowring.frag)
inline double outsideSdf(double px, double py, double hw, double hh, double r) {
    const double qx = std::abs(px) - hw + r;
    const double qy = std::abs(py) - hh + r;
    const double mx = std::max(qx, 0.0);
    const double my = std::max(qy, 0.0);
    const double len = (mx == 0.0) ? my : ((my == 0.0) ? mx : std::sqrt(mx * mx + my * my));
    return len + std::min(std::max(qx, qy), 0.0) - r;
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

struct ShimmerWave {
    double s;
    double amp;
    double invF;
};

// Identical wave formula to focusglowring.frag; hoisted per column/row across straight ring bands
inline ShimmerWave evalWave(double s, double time, double baseFalloff) {
    const double w1 = std::sin(s * 0.015 - time * 2.3);
    const double w2 = std::sin(s * 0.041 + time * 1.5);
    const double w3 = std::sin(s * 0.089 - time * 3.1);
    const double crest = std::clamp(0.45 + 0.30 * w1 + 0.20 * w2 + 0.10 * w3, 0.0, 1.0);
    const double f = baseFalloff * (0.72 + 0.52 * crest);
    return ShimmerWave{ s, 0.16 + 0.84 * crest, 1.0 / f };
}

// Broad, silky divergence-free 2D curl vector (long spatial wavelength so particles flow in sweeping curves, not
// squiggles)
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

inline float distToRect(float x, float y, float left, float top, float right, float bottom) {
    const float dx = x - std::clamp(x, left, right);
    const float dy = y - std::clamp(y, top, bottom);
    return std::sqrt(dx * dx + dy * dy);
}

} // namespace

FocusGlowParticles::FocusGlowParticles(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

QVector<FocusGlowParticles::SampledDot> FocusGlowParticles::sampleRingCells(const QRectF& rect, double time) const {
    QVector<SampledDot> dots;
    const double rw = rect.width();
    const double rh = rect.height();
    if (rw <= 0.0 || rh <= 0.0)
        return dots;

    const double rx = rect.x();
    const double ry = rect.y();
    const double rRight = rx + rw;
    const double rBottom = ry + rh;
    const double hw = rw * 0.5;
    const double hh = rh * 0.5;
    const double rcx = rx + hw;
    const double rcy = ry + hh;
    const double invW = 1.0 / rw;
    const double invH = 1.0 / rh;

    const double cell = std::max(m_cell, 1.0);
    const double reach = std::max(m_reach, cell);
    const double corner = m_corner;
    const double falloff = std::max(m_falloff, 1.0);
    const double perim = std::max(2.0 * (rw + rh), 1.0);
    const double invPerim = 1.0 / perim;

    // Do not clamp to this monitor's bounds so cross-monitor flights can sample source/target rings on the adjacent
    // monitor
    const int minGx = static_cast<int>(std::floor((rx - reach) / cell));
    const int maxGx = static_cast<int>(std::floor((rRight + reach) / cell));
    const int minGy = static_cast<int>(std::floor((ry - reach) / cell));
    const int maxGy = static_cast<int>(std::floor((rBottom + reach) / cell));

    if (minGx > maxGx || minGy > maxGy)
        return dots;

    // Integer cell split lines so the 4 strips cover the rounded corners with zero overlap
    const int innerMinGx = static_cast<int>(std::floor((rx + corner) / cell)) + 1;
    const int innerMaxGx = static_cast<int>(std::floor((rRight - corner) / cell)) - 1;
    const int innerMinGy = static_cast<int>(std::floor((ry + corner) / cell)) + 1;
    const int innerMaxGy = static_cast<int>(std::floor((rBottom - corner) / cell)) - 1;

    dots.reserve(static_cast<qsizetype>(perim / cell * 0.9) + 256);

    auto testWithWave = [&](int gx, int gy, double cx, double cy, const ShimmerWave& wave) {
        const double d = outsideSdf(cx - rcx, cy - rcy, hw, hh, corner);
        if (d < 0.0 || d > 14.5)
            return;
        const double edgeTaper = smoothstep(14.5, 9.5, d);
        const double upper = wave.amp * edgeTaper;
        if (upper <= 0.03)
            return;
        const double order =
            fract(static_cast<double>(gx) * 0.7548776662 + static_cast<double>(gy) * 0.5698402910) * 0.94 + 0.03;
        if (upper <= order)
            return;
        if (upper * std::exp(-d * wave.invF) > order) {
            dots.push_back(SampledDot{
                static_cast<float>(gx * cell),
                static_cast<float>(gy * cell),
                static_cast<float>(wave.s * invPerim),
                static_cast<float>(std::clamp((cx - rx) * invW, 0.0, 1.0)),
                static_cast<float>(std::clamp((cy - ry) * invH, 0.0, 1.0)),
            });
        }
    };

    auto testExact = [&](int gx, int gy, double cx, double cy) {
        const double d = outsideSdf(cx - rcx, cy - rcy, hw, hh, corner);
        if (d < 0.0 || d > 14.5)
            return;
        const double edgeTaper = smoothstep(14.5, 9.5, d);
        if (edgeTaper <= 0.03)
            return;
        const double order =
            fract(static_cast<double>(gx) * 0.7548776662 + static_cast<double>(gy) * 0.5698402910) * 0.94 + 0.03;
        if (edgeTaper <= order)
            return;
        const double s = alongPerimeter(cx - rx, cy - ry, rw, rh);
        const auto wave = evalWave(s, time, falloff);
        if (wave.amp * std::exp(-d * wave.invF) * edgeTaper > order) {
            dots.push_back(SampledDot{
                static_cast<float>(gx * cell),
                static_cast<float>(gy * cell),
                static_cast<float>(s * invPerim),
                static_cast<float>(std::clamp((cx - rx) * invW, 0.0, 1.0)),
                static_cast<float>(std::clamp((cy - ry) * invH, 0.0, 1.0)),
            });
        }
    };

    const bool hasVertMid = (innerMinGy <= innerMaxGy && innerMinGx <= innerMaxGx);
    const int topEnd = hasVertMid ? (innerMinGy - 1) : maxGy;
    const int botStart = innerMaxGy + 1;

    // Top band: column-major so every cell with cy <= ry shares one hoisted wave evaluation
    for (int gx = minGx; gx <= maxGx; ++gx) {
        const double cx = (static_cast<double>(gx) + 0.5) * cell;
        const auto colWave = evalWave(std::clamp(cx - rx, 0.0, rw), time, falloff);
        for (int gy = minGy; gy <= topEnd; ++gy) {
            const double cy = (static_cast<double>(gy) + 0.5) * cell;
            if (cy <= ry)
                testWithWave(gx, gy, cx, cy, colWave);
            else
                testExact(gx, gy, cx, cy);
        }
    }

    if (hasVertMid) {
        // Middle left & right bands: row-major so every cell outside the rect horizontally shares one wave eval
        const int leftEnd = std::min(maxGx, innerMinGx - 1);
        const int rightStart = std::max(minGx, innerMaxGx + 1);
        for (int gy = innerMinGy; gy <= innerMaxGy; ++gy) {
            const double cy = (static_cast<double>(gy) + 0.5) * cell;
            const double clampedY = std::clamp(cy - ry, 0.0, rh);
            if (minGx <= leftEnd) {
                const auto leftWave = evalWave(2.0 * (rw + rh) - clampedY, time, falloff);
                for (int gx = minGx; gx <= leftEnd; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx <= rx)
                        testWithWave(gx, gy, cx, cy, leftWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }
            if (rightStart <= maxGx) {
                const auto rightWave = evalWave(rw + clampedY, time, falloff);
                for (int gx = rightStart; gx <= maxGx; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx >= rRight)
                        testWithWave(gx, gy, cx, cy, rightWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }
        }

        // Bottom band: column-major so every cell with cy >= rBottom shares one hoisted wave evaluation
        for (int gx = minGx; gx <= maxGx; ++gx) {
            const double cx = (static_cast<double>(gx) + 0.5) * cell;
            const auto colWave = evalWave(2.0 * rw + rh - std::clamp(cx - rx, 0.0, rw), time, falloff);
            for (int gy = botStart; gy <= maxGy; ++gy) {
                const double cy = (static_cast<double>(gy) + 0.5) * cell;
                if (cy >= rBottom)
                    testWithWave(gx, gy, cx, cy, colWave);
                else
                    testExact(gx, gy, cx, cy);
            }
        }
    }

    return dots;
}

void FocusGlowParticles::startTransition(
    const QRectF& fromRect, const QRectF& toRect, qreal currentTime, const QPointF& scrollDelta, qreal durationSec) {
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
    const bool apartX =
        hasFrom && (fromRect.right() <= toRect.left() + 36.0 || toRect.right() <= fromRect.left() + 36.0);
    const bool apartY =
        hasFrom && (fromRect.bottom() <= toRect.top() + 36.0 || toRect.bottom() <= fromRect.top() + 36.0);

    // Build source particle pool: either live mid-flight particles (seamless redirect!) or exact cells of fromRect
    struct SourceEntry {
        float x;
        float y;
        float vx;
        float vy;
        float mappedU;
        float sideBias;
        float edgeCenter;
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
            sources.push_back(SourceEntry{
                p.x, p.y, p.carryVx, p.carryVy, static_cast<float>(s / toPerim), ny - 0.5f, p.edgeCenter });
        }
    } else if (hasFrom) {
        const auto fromDots = sampleRingCells(fromRect, static_cast<double>(currentTime));
        sources.reserve(fromDots.size());
        for (const auto& d : fromDots) {
            const double dnx = static_cast<double>(apartX ? (1.0f - d.nx) : d.nx);
            const double dny = static_cast<double>(apartY ? (1.0f - d.ny) : d.ny);
            const double mappedS =
                alongPerimeter(dnx * toRect.width(), dny * toRect.height(), toRect.width(), toRect.height());
            const float edgeMidX = 1.0f - std::abs(2.0f * d.nx - 1.0f);
            const float edgeMidY = 1.0f - std::abs(2.0f * d.ny - 1.0f);
            const float ec = std::max(edgeMidX, edgeMidY);
            sources.push_back(
                SourceEntry{ d.x, d.y, 0.0f, 0.0f, static_cast<float>(mappedS / toPerim), d.ny - 0.5f, ec });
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
    float maxDistToTarget = 1.0f;
    float maxTravel = 1.0f;
    const int nTarget = static_cast<int>(targetDots.size());
    const int nSource = static_cast<int>(sources.size());
    const float toLeft = static_cast<float>(toRect.left());
    const float toTop = static_cast<float>(toRect.top());
    const float toRight = static_cast<float>(toRect.right());
    const float toBottom = static_cast<float>(toRect.bottom());

    struct ParticleMetrics {
        float travel;
        float dNear;
    };

    const int maxCount = nTarget + (nSource > nTarget ? std::min(nSource - nTarget, 600) : 0);
    QVector<Particle> next;
    QVector<ParticleMetrics> metrics;
    next.reserve(maxCount);
    metrics.reserve(maxCount);

    auto makeParticle = [&](const SourceEntry& src, const SampledDot& dst, int seedIdx, float radScale, bool fadingIn,
                            bool fadingOut, float& outTravel) {
        Particle p;
        p.x = src.x;
        p.y = src.y;
        p.prevX = src.x;
        p.prevY = src.y;
        p.startX = src.x;
        p.startY = src.y;
        p.dx = dst.x - src.x;
        p.dy = dst.y - src.y;
        p.carryVx = std::clamp(src.vx, -1800.0f, 1800.0f);
        p.carryVy = std::clamp(src.vy, -1800.0f, 1800.0f);

        // Precompute static midpoint curl + organic scatter offset once so advance() never runs hypot/curl per frame
        const float travel = std::sqrt(p.dx * p.dx + p.dy * p.dy);
        outTravel = travel;
        const float arcAmp = std::clamp(travel * 0.055f + m_scrollMag * 0.045f, 6.0f, 44.0f);
        const float scatterAmp = std::clamp(travel * 0.042f + m_scrollMag * 0.035f, 5.0f, 36.0f);
        float arcX = 0.0f;
        float arcY = 0.0f;
        evalCurl(0.5 * static_cast<double>(src.x + dst.x), 0.5 * static_cast<double>(src.y + dst.y), m_flowSeed * 0.3,
            m_flowSeed, arcX, arcY);
        const float angle = hash01(seedIdx, 1) * static_cast<float>(2.0 * kPi);
        const float rad = radScale > 0.0f ? (0.25f + 0.75f * hash01(seedIdx, 2)) : 1.0f;
        p.arcOffsetX = arcX * arcAmp + std::cos(angle) * rad * scatterAmp;
        p.arcOffsetY = arcY * arcAmp + std::sin(angle) * rad * scatterAmp;

        p.scrollSpread = hash01(seedIdx, 3);
        p.sideBias = src.sideBias;
        p.edgeCenter = src.edgeCenter;
        p.fadingIn = fadingIn;
        p.fadingOut = fadingOut;
        p.alpha = fadingIn ? 0.0f : 1.0f;
        return p;
    };

    // Pair every target dot with a source dot via monotone perimeter correspondence
    const int fadeInStride = nTarget > nSource ? std::max(1, nTarget / std::max(1, nTarget - nSource)) : 0;
    for (int i = 0; i < nTarget; ++i) {
        const int si =
            (nTarget > 1) ? static_cast<int>(std::llround(static_cast<double>(i) * (nSource - 1) / (nTarget - 1))) : 0;
        const auto& src = sources[std::clamp(si, 0, nSource - 1)];
        const auto& dst = targetDots[i];
        const bool fadingIn = fadeInStride > 0 && (i % fadeInStride) == 0;

        float travel = 0.0f;
        auto p = makeParticle(src, dst, i, 1.0f, fadingIn, false, travel);
        const float dNear = distToRect(src.x, src.y, toLeft, toTop, toRight, toBottom);
        maxDistToTarget = std::max(maxDistToTarget, dNear);
        maxTravel = std::max(maxTravel, travel);
        next.push_back(p);
        metrics.push_back(ParticleMetrics{ travel, dNear });
    }

    // Keep excess source dots briefly fading out as they begin moving so takeoff never drops dots abruptly
    if (nSource > nTarget) {
        const int excess = nSource - nTarget;
        const int step = std::max(1, nSource / excess);
        for (int i = 0; i < nSource && next.size() < nTarget + std::min(excess, 600); i += step) {
            const int ti = std::clamp(
                static_cast<int>(std::llround(static_cast<double>(i) * (nTarget - 1) / std::max(1, nSource - 1))), 0,
                nTarget - 1);
            float travel = 0.0f;
            const auto& src = sources[i];
            next.push_back(makeParticle(src, targetDots[ti], i + 4096, 0.0f, false, true, travel));
            metrics.push_back(ParticleMetrics{ travel, distToRect(src.x, src.y, toLeft, toTop, toRight, toBottom) });
        }
    }

    // Assign wavefront launch delays & per-particle durations so everything lands crisply within dur
    const bool scrollWave = m_scrollMag > 24.0f;
    const float scrollDirX = scrollWave ? (m_scrollKickX / m_scrollMag) : 0.0f;
    const float scrollDirY = scrollWave ? (m_scrollKickY / m_scrollMag) : 0.0f;

    float minProj = 1e9f;
    float maxProj = -1e9f;
    if (scrollWave) {
        for (const auto& p : std::as_const(next)) {
            const float proj = p.startX * scrollDirX + p.startY * scrollDirY;
            minProj = std::min(minProj, proj);
            maxProj = std::max(maxProj, proj);
        }
    }
    const float invProjSpan = 1.0f / std::max(maxProj - minProj, 1.0f);
    const float invMaxDist = 1.0f / maxDistToTarget;
    const float invMaxTravel = 1.0f / maxTravel;
    const float durF = static_cast<float>(dur);
    const float minFlight = durF * (scrollWave ? 0.62f : 0.44f);
    const bool useScrollProj = scrollWave && maxDistToTarget < 120.0f;

    m_maxEnd = 0.0;
    for (int i = 0; i < next.size(); ++i) {
        auto& p = next[i];
        const auto& m = metrics[i];
        const float jitter = hash01(i, 4);

        const float waveNorm =
            useScrollProj
                ? std::clamp((p.startX * scrollDirX + p.startY * scrollDirY - minProj) * invProjSpan, 0.0f, 1.0f)
                : std::clamp(m.dNear * invMaxDist, 0.0f, 1.0f);

        // Gentle parabolic bow along the far edge + organic dispersion stagger so the border breaks up and rearranges
        const float centerBow = (waveNorm > 0.55f) ? p.edgeCenter : 0.0f;
        const float delay = durF * (0.24f * waveNorm + 0.06f * centerBow + 0.055f * jitter);
        const float distFrac = std::clamp(m.travel * invMaxTravel, 0.0f, 1.0f);
        const float durJitter = 0.90f + 0.20f * hash01(i, 5);
        const float maxFlight = std::max(durF - delay, 0.10f);
        const float baseFlight = minFlight + (maxFlight - minFlight) * (0.30f + 0.70f * distFrac);
        const float flight = std::clamp(baseFlight * durJitter, 0.10f, maxFlight);

        p.delay = delay;
        p.duration = flight;
        m_maxEnd = std::max(m_maxEnd, static_cast<double>(delay + flight));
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
    const double step =
        m_firstTick ? std::min(static_cast<double>(dt), 0.012) : std::clamp(static_cast<double>(dt), 0.001, 0.04);
    m_firstTick = false;
    m_elapsed += step;

    const float elapsedF = static_cast<float>(m_elapsed);
    const float stepF = static_cast<float>(step);
    const float invStepF = 1.0f / stepF;
    const float fadeInPre = stepF / 0.05f;
    const float fadeInAct = stepF / 0.07f;
    const bool hasScroll = m_scrollMag > 1.0f;
    const float perpX = hasScroll ? (-m_scrollKickY / m_scrollMag) : 0.0f;
    const float perpY = hasScroll ? (m_scrollKickX / m_scrollMag) : 0.0f;

    for (auto& p : m_particles) {
        p.prevX = p.x;
        p.prevY = p.y;

        const float localT = elapsedF - p.delay;
        if (localT <= 0.0f) {
            if (p.fadingIn)
                p.alpha = std::min(1.0f, p.alpha + fadeInPre);
            continue;
        }

        const float u = std::clamp(localT / p.duration, 0.0f, 1.0f);
        // Ease-out quint: immediate fast burst from old border with silky, zero-shake lock-in on the new window
        const float inv = 1.0f - u;
        const float inv2 = inv * inv;
        const float ease = 1.0f - inv2 * inv2 * inv;

        float x = p.startX + p.dx * ease;
        float y = p.startY + p.dy * ease;

        // Preserve gentle mid-flight momentum if redirected (e.g. rapid mouse pass-through across windows)
        if (p.carryVx != 0.0f || p.carryVy != 0.0f) {
            const float mEnv = u * inv2 * 0.07f;
            x += p.carryVx * mEnv;
            y += p.carryVy * mEnv;
        }

        // Scroll-ride sweeping arc when Hyprland's scrolling layout shifted the previous window
        if (hasScroll) {
            const float sEnv = fastSinPi(std::sqrt(u));
            const float reach = 0.80f + 0.35f * p.scrollSpread;
            x += m_scrollKickX * sEnv * reach;
            y += m_scrollKickY * sEnv * reach;
            const float pinch = -p.sideBias * m_scrollMag * 0.28f * sEnv;
            x += perpX * pinch;
            y += perpY * pinch;
        }

        // Couple static arc + dispersion strictly to spatial progress `ease` so particles converge cleanly on arrival
        const float spatialEnv = fastSinPi(ease);
        if (spatialEnv > 0.0001f) {
            x += p.arcOffsetX * spatialEnv;
            y += p.arcOffsetY * spatialEnv;
        }

        p.x = x;
        p.y = y;
        p.carryVx = (p.x - p.prevX) * invStepF;
        p.carryVy = (p.y - p.prevY) * invStepF;

        if (p.fadingIn)
            p.alpha = std::min(1.0f, p.alpha + fadeInAct);
        if (p.fadingOut)
            p.alpha = std::max(0.0f, 1.0f - u * 1.8f);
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
        auto* geom = new QSGGeometry(dotAttributes(), 0, 0, QSGGeometry::UnsignedIntType);
        geom->setDrawingMode(QSGGeometry::DrawTriangles);
        geom->setVertexDataPattern(QSGGeometry::StreamPattern);
        geom->setIndexDataPattern(QSGGeometry::StaticPattern);
        node->setGeometry(geom);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* mat = new ParticleMaterial;
        mat->setFlag(QSGMaterial::Blending);
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
        m_inkDirty = true;
        m_lastVertexDots = 0;
    }

    auto* geom = node->geometry();
    if (!m_active || m_particles.isEmpty()) {
        if (m_lastVertexDots != 0 || geom->vertexCount() != 0) {
            geom->allocate(0, 0);
            geom->markVertexDataDirty();
            geom->markIndexDataDirty();
            node->markDirty(QSGNode::DirtyGeometry);
            m_lastVertexDots = 0;
        }
        return node;
    }

    const float sz = static_cast<float>(m_dotSize);
    const float viewW = static_cast<float>(width());
    const float viewH = static_cast<float>(height());
    const bool clipView = viewW > 0.0f && viewH > 0.0f;

    auto isVisible = [&](const Particle& p) {
        return p.alpha > 0.01f && (!clipView || (p.x + sz >= 0.0f && p.y + sz >= 0.0f && p.x <= viewW && p.y <= viewH));
    };

    int visibleCount = 0;
    for (const auto& p : std::as_const(m_particles)) {
        if (isVisible(p))
            ++visibleCount;
    }

    if (visibleCount == 0) {
        if (m_lastVertexDots != 0 || geom->vertexCount() != 0) {
            geom->allocate(0, 0);
            geom->markVertexDataDirty();
            geom->markIndexDataDirty();
            node->markDirty(QSGNode::DirtyGeometry);
            m_lastVertexDots = 0;
        }
        return node;
    }

    // Re-upload material UBO whenever ink changed OR transitioning from 0 -> >0 vertices so QSGBatchRenderer never
    // leaves the uniform buffer zeroed after skipping a 0-vertex frame
    if (m_inkDirty || m_lastVertexDots == 0) {
        auto* mat = static_cast<ParticleMaterial*>(node->material());
        mat->uniforms.pad[0] = 0.0f;
        mat->uniforms.pad[1] = 0.0f;
        mat->uniforms.pad[2] = 0.0f;
        writePremulColor(m_ink, mat->uniforms.ink);
        node->markDirty(QSGNode::DirtyMaterial);
        m_inkDirty = false;
    }

    // Reuse vertex & index buffers in-place when dot count is unchanged (95%+ of flight frames)
    if (visibleCount != m_lastVertexDots) {
        geom->allocate(visibleCount * 4, visibleCount * 6);
        auto* idx = geom->indexDataAsUInt();
        for (int i = 0; i < visibleCount; ++i) {
            const uint32_t base = static_cast<uint32_t>(i) * 4u;
            *idx++ = base;
            *idx++ = base + 1u;
            *idx++ = base + 2u;
            *idx++ = base + 1u;
            *idx++ = base + 3u;
            *idx++ = base + 2u;
        }
        geom->markIndexDataDirty();
        m_lastVertexDots = visibleCount;
    }

    auto* v = static_cast<DotVertex*>(geom->vertexData());
    for (const auto& p : std::as_const(m_particles)) {
        if (!isVisible(p))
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
        *v++ = DotVertex{ x1, y1, a };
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
    m_inkDirty = true;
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
