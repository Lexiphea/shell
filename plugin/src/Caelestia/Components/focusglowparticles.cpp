#include "focusglowparticles.hpp"

#include <qsggeometry.h>
#include <qsgmaterial.h>
#include <qsgmaterialshader.h>
#include <qsgnode.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <numbers>
#include <utility>

namespace caelestia::shell::components {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr double k_pi = std::numbers::pi;
constexpr double k_r2X = 0.7548776662;
constexpr double k_r2Y = 0.5698402910;
constexpr int k_shimmerIntervalMs = 50;

const QSGGeometry::AttributeSet& dotAttributes() {
    static const QSGGeometry::Attribute k_attrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 1, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet k_set = { .count = 2, .stride = 12, .attributes = k_attrs };
    return k_set;
}

const QSGGeometry::AttributeSet& ringPointAttributes() {
    static const QSGGeometry::Attribute k_attrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 4, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet k_set = { .count = 2, .stride = 24, .attributes = k_attrs };
    return k_set;
}

const QSGGeometry::AttributeSet& flightAttributes() {
    static const QSGGeometry::Attribute k_attrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 4, QSGGeometry::FloatType, false),
        QSGGeometry::Attribute::create(2, 3, QSGGeometry::FloatType, false),
        QSGGeometry::Attribute::create(3, 4, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet k_set = { .count = 4, .stride = 52, .attributes = k_attrs };
    return k_set;
}

// Matches std140 layout in focusglowparticles*.vert / focusglowparticles.frag starting at byte offset 68
struct ParticleUniforms {
    float elapsed;
    float hasCarry;
    float hasScroll;
    float ink[4];
};

static_assert(sizeof(ParticleUniforms) == 28);

// Matches std140 layout in focusglowring.vert/.frag starting at byte offset 68 (after qt_Matrix + qt_Opacity)
struct RingUniforms {
    float time;
    float gain;
    float cell;
    float dotSize;
    float corner;
    float falloff;
    float pad0;
    float now[4];
    float ink[4];
};

static_assert(sizeof(RingUniforms) == 60);

// Matches std140 layout in focusglowringpoints.vert/.frag starting at byte offset 68 (after qt_Matrix + qt_Opacity)
struct RingPointsUniforms {
    float time;
    float gain;
    float falloff;
    float ink[4];
};

static_assert(sizeof(RingPointsUniforms) == 28);

void writePremulColor(const QColor& c, float out[4]) {
    const auto a = c.alphaF();
    out[0] = c.redF() * a;
    out[1] = c.greenF() * a;
    out[2] = c.blueF() * a;
    out[3] = a;
}

class ParticleMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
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
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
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

class ParticleFlightMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        const auto c =
            // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
            std::memcmp(&uniforms, &static_cast<const ParticleFlightMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    ParticleUniforms uniforms{};
};

class ParticleFlightShader : public QSGMaterialShader {
public:
    ParticleFlightShader() {
        setShaderFileName(VertexStage, u":/shaders/focusglowparticlesflight.vert.qsb"_s);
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
        const auto& u = static_cast<ParticleFlightMaterial*>(newMaterial)->uniforms;
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(ParticleUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(ParticleUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* ParticleFlightMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new ParticleFlightShader;
}

class RingMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        const auto c = std::memcmp(&uniforms, &static_cast<const RingMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    RingUniforms uniforms{};
};

class RingShader : public QSGMaterialShader {
public:
    RingShader() {
        setShaderFileName(VertexStage, u":/shaders/focusglowring.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/shaders/focusglowring.frag.qsb"_s);
    }

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override {
        QByteArray* const buf = state.uniformData();
        Q_ASSERT(buf->size() >= 128);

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
        const auto& u = static_cast<RingMaterial*>(newMaterial)->uniforms;
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(RingUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(RingUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* RingMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new RingShader;
}

class RingPointsMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        const auto c =
            // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
            std::memcmp(&uniforms, &static_cast<const RingPointsMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    RingPointsUniforms uniforms{};
};

class RingPointsShader : public QSGMaterialShader {
public:
    RingPointsShader() {
        setShaderFileName(VertexStage, u":/shaders/focusglowringpoints.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/shaders/focusglowringpoints.frag.qsb"_s);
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
        const auto& u = static_cast<RingPointsMaterial*>(newMaterial)->uniforms;
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(RingPointsUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(RingPointsUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* RingPointsMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new RingPointsShader;
}

// Owns ring, vertex-evaluated point-ring, GPU flight & CPU quad particle child nodes to avoid allocate(0, 0) churn
class FocusGlowRootNode : public QSGNode {
public:
    QSGGeometryNode* ringNode = nullptr;
    QSGGeometryNode* ringPointsNode = nullptr;
    QSGGeometryNode* particleFlightNode = nullptr;
    QSGGeometryNode* particleNode = nullptr;
    bool ringAttached = false;
    bool ringPointsAttached = false;
    bool particleFlightAttached = false;
    bool particleAttached = false;

    ~FocusGlowRootNode() override {
        if (ringAttached)
            removeChildNode(ringNode);
        if (ringPointsAttached)
            removeChildNode(ringPointsNode);
        if (particleFlightAttached)
            removeChildNode(particleFlightNode);
        if (particleAttached)
            removeChildNode(particleNode);
        delete ringNode;
        delete ringPointsNode;
        delete particleFlightNode;
        delete particleNode;
    }

    void setRingAttached(bool attach) {
        if (ringAttached == attach)
            return;
        if (attach)
            appendChildNode(ringNode);
        else
            removeChildNode(ringNode);
        ringAttached = attach;
    }

    void setRingPointsAttached(bool attach) {
        if (ringPointsAttached == attach)
            return;
        if (attach)
            appendChildNode(ringPointsNode);
        else
            removeChildNode(ringPointsNode);
        ringPointsAttached = attach;
    }

    void setParticleFlightAttached(bool attach) {
        if (particleFlightAttached == attach)
            return;
        if (attach)
            appendChildNode(particleFlightNode);
        else
            removeChildNode(particleFlightNode);
        particleFlightAttached = attach;
    }

    void setParticleAttached(bool attach) {
        if (particleAttached == attach)
            return;
        if (attach)
            appendChildNode(particleNode);
        else
            removeChildNode(particleNode);
        particleAttached = attach;
    }
};

inline double fract(double x) {
    return x - std::floor(x);
}

// Fast inline exp(x) for x in [-1.2, 0.2] (max relative error < 1.6e-6 on [-1, 0]); replaces ~12k exp@GLIBC calls
inline double fastExpSmall(double x) {
    if (x < -1.2 || x > 0.2)
        return std::exp(x);
    constexpr double k_expNegHalf = 0.60653065971263342360;
    const double u = x + 0.5;
    return k_expNegHalf *
           (1.0 + u * (1.0 + u * (0.5 + u * (1.0 / 6.0 + u * (1.0 / 24.0 + u * (1.0 / 120.0 + u * (1.0 / 720.0)))))));
}

inline uint32_t hashU32(int i, int salt) {
    uint32_t h = static_cast<uint32_t>(i) * 0x9e3779b1u ^ static_cast<uint32_t>(salt) * 0x85ebca6bu;
    h ^= h >> 16u;
    h *= 0x7feb352du;
    h ^= h >> 15u;
    h *= 0x846ca68bu;
    h ^= h >> 16u;
    return h;
}

// Fast deterministic integer hash in [0, 1) (replaces slow std::sin hashing)
inline float hash01(int i, int salt) {
    return static_cast<float>(hashU32(i, salt) >> 8u) * (1.0f / 16777216.0f);
}

// Precomputed 256-entry unit-circle LUT for random scatter angles (eliminates ~4000 sincosf calls per focus switch)
const std::array<std::pair<float, float>, 256>& scatterLut() {
    static const auto k_lut = [] {
        std::array<std::pair<float, float>, 256> lut{};
        for (size_t i = 0; i < lut.size(); ++i) {
            const double ang = static_cast<double>(i) * (2.0 * k_pi / 256.0);
            lut[i] = { static_cast<float>(std::cos(ang)), static_cast<float>(std::sin(ang)) };
        }
        return lut;
    }();
    return k_lut;
}

// Fast SSE2-friendly floor/round without libm PLT calls (exact on finite screen-range floats)
inline float fastFloor(float x) {
    const int i = static_cast<int>(x);
    return static_cast<float>(i - (static_cast<float>(i) > x ? 1 : 0));
}

inline float fastRound(float x) {
    return static_cast<float>(static_cast<int>(x >= 0.0f ? (x + 0.5f) : (x - 0.5f)));
}

// Fast sin(pi * x) for x in [0, 1]: exact at 0, 0.5, 1; max error < 0.0011
inline float fastSinPi(float x) {
    const float p = 4.0f * x * (1.0f - x);
    return p * (0.775f + 0.225f * p);
}

// Fast minimax sin/cos for decorative curl field (max error < 2e-5)
inline void fastSinCos(float x, float& outS, float& outC) {
    constexpr float k_invTwoPi = 0.15915494309189533577f;
    constexpr float k_twoPi = 6.28318530717958647692f;
    constexpr float k_halfPi = 1.57079632679489661923f;
    constexpr auto k_piF = static_cast<float>(k_pi);

    float r = x - fastRound(x * k_invTwoPi) * k_twoPi;
    float cSign = 1.0f;
    if (r > k_halfPi) {
        r = k_piF - r;
        cSign = -1.0f;
    } else if (r < -k_halfPi) {
        r = -k_piF - r;
        cSign = -1.0f;
    }
    const float r2 = r * r;
    outS = r * (1.0f + r2 * (-0.166666567f + r2 * (0.0083330255f - 0.000198074187f * r2)));
    outC = cSign * (1.0f + r2 * (-0.49999994f + r2 * (0.041666031f - 0.001388652f * r2)));
}

inline float fastCos(float x) {
    float s = 0.0f;
    float c = 0.0f;
    fastSinCos(x, s, c);
    return c;
}

// Hoisted time/seed curl field constants so startTransition() never recomputes loop-invariant phases per particle
struct CurlField {
    float phaseA1;
    float phaseB1;
    float phaseDiff;
    float phaseSum;

    CurlField(float t, float seed)
        : phaseA1(t * 1.4f + seed)
        , phaseB1(-t * 1.1f + seed * 1.7f)
        , phaseDiff(t * 3.3f + seed * 1.4f)
        , phaseSum(t * 0.3f + seed * 3.2f) {}

    void eval(float x, float y, float& outX, float& outY) const {
        float sa1 = 0.0f;
        float ca1 = 0.0f;
        float sb1 = 0.0f;
        float cb1 = 0.0f;
        fastSinCos(x * 0.0028f + phaseA1, sa1, ca1);
        fastSinCos(y * 0.0031f + phaseB1, sb1, cb1);

        const float diff = x * (0.0056f * 0.15f) - y * (0.0056f * 1.85f) + phaseDiff;
        const float sum = x * (0.0056f * 1.85f) - y * (0.0056f * 0.15f) + phaseSum;
        outX = -sa1 * sb1 - 0.35f * fastCos(diff);
        outY = -ca1 * cb1 - 0.35f * fastCos(sum);
    }
};

// Signed distance from (px, py) to a rounded rect centred on the origin (identical to focusglowring.frag)
inline double outsideSdf(double px, double py, double hw, double hh, double r) {
    const double qx = std::abs(px) - hw + r;
    const double qy = std::abs(py) - hh + r;
    const double mx = std::max(qx, 0.0);
    const double my = std::max(qy, 0.0);
    double len = my;
    if (mx > 0.0)
        len = my > 0.0 ? std::sqrt(mx * mx + my * my) : mx;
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

// Identical wave formula to focusglowring.frag; used for corner cells
inline ShimmerWave evalWave(double s, double time, double baseFalloff) {
    const double w1 = std::sin(s * 0.015 - time * 2.3);
    const double w2 = std::sin(s * 0.041 + time * 1.5);
    const double w3 = std::sin(s * 0.089 - time * 3.1);
    const double crest = std::clamp(0.45 + 0.30 * w1 + 0.20 * w2 + 0.10 * w3, 0.0, 1.0);
    const double f = baseFalloff * (0.72 + 0.52 * crest);
    return ShimmerWave{ .s = s, .amp = 0.16 + 0.84 * crest, .invF = 1.0 / f };
}

// Phasor rotation stepper for constant-stride straight spans (eliminates ~18k std::sin() calls per focus switch)
struct WaveStepper {
    double s = 0.0;
    double stepS = 2.0;
    double baseFalloff = 3.8;
    double s1 = 0.0;
    double c1 = 1.0;
    double s2 = 0.0;
    double c2 = 1.0;
    double s3 = 0.0;
    double c3 = 1.0;
    double ds1 = 0.0;
    double dc1 = 1.0;
    double ds2 = 0.0;
    double dc2 = 1.0;
    double ds3 = 0.0;
    double dc3 = 1.0;

    void init(double s0, double step, double time, double falloff) {
        s = s0;
        stepS = step;
        baseFalloff = falloff;
        sincos(s0 * 0.015 - time * 2.3, &s1, &c1);
        sincos(s0 * 0.041 + time * 1.5, &s2, &c2);
        sincos(s0 * 0.089 - time * 3.1, &s3, &c3);
        sincos(step * 0.015, &ds1, &dc1);
        sincos(step * 0.041, &ds2, &dc2);
        sincos(step * 0.089, &ds3, &dc3);
    }

    [[nodiscard]] ShimmerWave eval() const {
        const double crest = std::clamp(0.45 + 0.30 * s1 + 0.20 * s2 + 0.10 * s3, 0.0, 1.0);
        const double f = baseFalloff * (0.72 + 0.52 * crest);
        return ShimmerWave{ .s = s, .amp = 0.16 + 0.84 * crest, .invF = 1.0 / f };
    }

    void advance() {
        s += stepS;
        const double ns1 = s1 * dc1 + c1 * ds1;
        c1 = c1 * dc1 - s1 * ds1;
        s1 = ns1;
        const double ns2 = s2 * dc2 + c2 * ds2;
        c2 = c2 * dc2 - s2 * ds2;
        s2 = ns2;
        const double ns3 = s3 * dc3 + c3 * ds3;
        c3 = c3 * dc3 - s3 * ds3;
        s3 = ns3;
    }
};

template <typename T, typename Less> void insertionSort(std::vector<T>& vec, Less less) {
    const auto n = vec.size();
    auto* data = vec.data();
    for (size_t i = 1; i < n; ++i) {
        if (!less(data[i], data[i - 1]))
            continue;
        const T key = data[i];
        size_t j = i;
        while (j > 0 && less(key, data[j - 1])) {
            data[j] = data[j - 1];
            --j;
        }
        data[j] = key;
    }
}

inline float distToRect(float x, float y, float left, float top, float right, float bottom) {
    const float adx = std::abs(x - std::clamp(x, left, right));
    const float ady = std::abs(y - std::clamp(y, top, bottom));
    if (adx <= 0.0f)
        return ady;
    return ady <= 0.0f ? adx : std::sqrt(adx * adx + ady * ady);
}

inline void writeClippedQuad(QSGGeometry::Point2D* v, float x, float y, float w, float h, float viewW, float viewH) {
    const float l = std::max(x, 0.0f);
    const float t = std::max(y, 0.0f);
    const float r = std::max(std::min(x + w, viewW), l);
    const float b = std::max(std::min(y + h, viewH), t);
    v[0].set(l, t);
    v[1].set(r, t);
    v[2].set(l, b);
    v[3].set(r, b);
}

inline void writeEmptyQuad(QSGGeometry::Point2D* v) {
    v[0].set(0.0f, 0.0f);
    v[1].set(0.0f, 0.0f);
    v[2].set(0.0f, 0.0f);
    v[3].set(0.0f, 0.0f);
}

} // namespace

FocusGlowParticles::FocusGlowParticles(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
    m_shimmerTimer.setInterval(k_shimmerIntervalMs);
    QObject::connect(&m_shimmerTimer, &QTimer::timeout, this, [this] {
        const double dt = std::clamp(static_cast<double>(m_shimmerClock.restart()) * 0.001, 0.001, 0.15);
        m_time += dt;
        if (m_ringSettledTicks < 2)
            ++m_ringSettledTicks;
        prepareRingPointCells();
        update();
    });
}

void FocusGlowParticles::syncShimmerTimer() {
    const bool want = isVisible() && !m_active && !m_shimmerPaused && m_gain > 0.0 && !m_stripRect.isEmpty();
    if (want) {
        if (!m_shimmerTimer.isActive()) {
            m_shimmerClock.start();
            m_shimmerTimer.start();
        }
    } else {
        m_shimmerTimer.stop();
    }
}

void FocusGlowParticles::itemChange(ItemChange change, const ItemChangeData& value) {
    QQuickItem::itemChange(change, value);
    if (change == ItemVisibleHasChanged || change == ItemSceneChange) {
        syncShimmerTimer();
    }
}

void FocusGlowParticles::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        m_ringGeomDirty = true;
        m_ringPointsCellsDirty = true;
        syncShimmerTimer();
        if (m_active && m_dotSize > 1.0)
            m_stageDirty = true;
        prepareRingPointCells();
        if (m_active || m_gain > 0.0)
            update();
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void FocusGlowParticles::sampleRingCells(const QRectF& rect, double time, std::vector<SampledDot>& dots) const {
    dots.clear();
    const double rw = rect.width();
    const double rh = rect.height();
    if (rw <= 0.0 || rh <= 0.0)
        return;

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
        return;

    // Integer cell split lines so the 4 strips cover the rounded corners with zero overlap
    const int innerMinGx = static_cast<int>(std::floor((rx + corner) / cell)) + 1;
    const int innerMaxGx = static_cast<int>(std::floor((rRight - corner) / cell)) - 1;
    const int innerMinGy = static_cast<int>(std::floor((ry + corner) / cell)) + 1;
    const int innerMaxGy = static_cast<int>(std::floor((rBottom - corner) / cell)) - 1;

    const auto est = static_cast<size_t>(perim / cell * 0.9) + 256;
    if (dots.capacity() < est)
        dots.reserve(est);

    const double straightLeft = rx + corner;
    const double straightRight = rRight - corner;
    const double straightTop = ry + corner;
    const double straightBottom = rBottom - corner;

    const int straightMinGx = std::max(minGx, static_cast<int>(std::ceil(straightLeft / cell - 0.5)));
    const int straightMaxGx = std::min(maxGx, static_cast<int>(std::floor(straightRight / cell - 0.5)));
    const int straightMinGy = std::max(innerMinGy, static_cast<int>(std::ceil(straightTop / cell - 0.5)));
    const int straightMaxGy = std::min(innerMaxGy, static_cast<int>(std::floor(straightBottom / cell - 0.5)));

    auto emitDot = [&](int gx, int gy, double cx, double cy, double s) {
        dots.push_back(SampledDot{
            .x = static_cast<float>(gx * cell),
            .y = static_cast<float>(gy * cell),
            .u = static_cast<float>(s * invPerim),
            .nx = static_cast<float>(std::clamp((cx - rx) * invW, 0.0, 1.0)),
            .ny = static_cast<float>(std::clamp((cy - ry) * invH, 0.0, 1.0)),
        });
    };

    const auto testWithWave = [&](int gx, int gy, double cx, double cy, const ShimmerWave& wave) {
        const double dist = outsideSdf(cx - rcx, cy - rcy, hw, hh, corner);
        if (dist < 0.0 || dist > 14.5)
            return;
        const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
        const double upper = wave.amp * edgeTaper;
        if (upper <= 0.03)
            return;
        const double order = fract(static_cast<double>(gx) * k_r2X + static_cast<double>(gy) * k_r2Y) * 0.94 + 0.03;
        if (upper <= order)
            return;
        if (upper * std::exp(-dist * wave.invF) > order)
            emitDot(gx, gy, cx, cy, wave.s);
    };

    const auto testExact = [&](int gx, int gy, double cx, double cy) {
        const double dist = outsideSdf(cx - rcx, cy - rcy, hw, hh, corner);
        if (dist < 0.0 || dist > 14.5)
            return;
        const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
        if (edgeTaper <= 0.03)
            return;
        const double order = fract(static_cast<double>(gx) * k_r2X + static_cast<double>(gy) * k_r2Y) * 0.94 + 0.03;
        if (edgeTaper <= order)
            return;
        const double s = alongPerimeter(cx - rx, cy - ry, rw, rh);
        const auto wave = evalWave(s, time, falloff);
        if (wave.amp * std::exp(-dist * wave.invF) * edgeTaper > order)
            emitDot(gx, gy, cx, cy, s);
    };

    const bool hasVertMid = (innerMinGy <= innerMaxGy && innerMinGx <= innerMaxGx);
    const int topEnd = hasVertMid ? (innerMinGy - 1) : maxGy;
    const int botStart = innerMaxGy + 1;
    const int leftEnd = std::min(maxGx, innerMinGx - 1);
    const int rightStart = std::max(minGx, innerMaxGx + 1);

    // Highest gy with cy <= ry (closest outside row on top edge) and lowest gy with cy >= rBottom (bottom edge)
    const int topOutMax = std::min(topEnd, static_cast<int>(std::floor(ry / cell - 0.5)));
    const int botOutMin = std::max(botStart, static_cast<int>(std::ceil(rBottom / cell - 0.5)));
    const int leftOutMax = std::min(leftEnd, static_cast<int>(std::floor(rx / cell - 0.5)));
    const int rightOutMin = std::max(rightStart, static_cast<int>(std::ceil(rRight / cell - 0.5)));

    // Scan clockwise (top L->R, right T->B, bottom R->L, left B->T) so output is ~99% pre-sorted by perimeter u.
    // Along straight spans: phasor recurrence steps wave sines, inline fastExpSmall + sqrt(stepDecay) eliminate
    // exp@GLIBC calls, R2 threshold steps incrementally, and inner loops break immediately once tone <= 0.03.

    // 1. Top band (left -> right)
    const int topCornerLeftEnd = std::min(maxGx, straightMinGx - 1);
    for (int gx = minGx; gx <= topCornerLeftEnd; ++gx) {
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

    if (straightMinGx <= straightMaxGx && topOutMax >= minGy) {
        WaveStepper stepper;
        const double cx0 = (static_cast<double>(straightMinGx) + 0.5) * cell;
        stepper.init(cx0 - rx, cell, time, falloff);
        const double cy0 = (static_cast<double>(topOutMax) + 0.5) * cell;
        const double d0 = ry - cy0;
        const bool halfCell = std::abs(d0 - 0.5 * cell) < 1e-9;
        double r2Col = fract(static_cast<double>(straightMinGx) * k_r2X + static_cast<double>(topOutMax) * k_r2Y);
        for (int gx = straightMinGx; gx <= straightMaxGx; ++gx) {
            const double cx = (static_cast<double>(gx) + 0.5) * cell;
            const auto colWave = stepper.eval();
            const double stepDecay = fastExpSmall(-cell * colWave.invF);
            double cy = cy0;
            double dist = d0;
            double decay = halfCell ? std::sqrt(stepDecay) : fastExpSmall(-d0 * colWave.invF);
            double r2 = r2Col;
            for (int gy = topOutMax; gy >= minGy && dist <= 14.5; --gy) {
                const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                const double tone = colWave.amp * decay * edgeTaper;
                if (tone <= 0.03)
                    break;
                if (tone > r2 * 0.94 + 0.03)
                    emitDot(gx, gy, cx, cy, colWave.s);
                cy -= cell;
                dist += cell;
                decay *= stepDecay;
                r2 -= k_r2Y;
                if (r2 < 0.0)
                    r2 += 1.0;
            }
            stepper.advance();
            r2Col += k_r2X;
            if (r2Col >= 1.0)
                r2Col -= 1.0;
        }
    }

    const int topCornerRightStart = std::max(topCornerLeftEnd + 1, straightMaxGx + 1);
    for (int gx = topCornerRightStart; gx <= maxGx; ++gx) {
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
        // 2. Right band (top -> bottom)
        if (rightStart <= maxGx) {
            const int rightCornerTopEnd = std::min(innerMaxGy, straightMinGy - 1);
            for (int gy = innerMinGy; gy <= rightCornerTopEnd; ++gy) {
                const double cy = (static_cast<double>(gy) + 0.5) * cell;
                const auto rightWave = evalWave(rw + std::clamp(cy - ry, 0.0, rh), time, falloff);
                for (int gx = rightStart; gx <= maxGx; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx >= rRight)
                        testWithWave(gx, gy, cx, cy, rightWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }

            if (straightMinGy <= straightMaxGy && rightOutMin <= maxGx) {
                WaveStepper stepper;
                const double cy0 = (static_cast<double>(straightMinGy) + 0.5) * cell;
                stepper.init(rw + (cy0 - ry), cell, time, falloff);
                const double cx0 = (static_cast<double>(rightOutMin) + 0.5) * cell;
                const double d0 = cx0 - rRight;
                const bool halfCell = std::abs(d0 - 0.5 * cell) < 1e-9;
                double r2Row =
                    fract(static_cast<double>(rightOutMin) * k_r2X + static_cast<double>(straightMinGy) * k_r2Y);
                for (int gy = straightMinGy; gy <= straightMaxGy; ++gy) {
                    const double cy = (static_cast<double>(gy) + 0.5) * cell;
                    const auto rightWave = stepper.eval();
                    const double stepDecay = fastExpSmall(-cell * rightWave.invF);
                    double cx = cx0;
                    double dist = d0;
                    double decay = halfCell ? std::sqrt(stepDecay) : fastExpSmall(-d0 * rightWave.invF);
                    double r2 = r2Row;
                    for (int gx = rightOutMin; gx <= maxGx && dist <= 14.5; ++gx) {
                        const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                        const double tone = rightWave.amp * decay * edgeTaper;
                        if (tone <= 0.03)
                            break;
                        if (tone > r2 * 0.94 + 0.03)
                            emitDot(gx, gy, cx, cy, rightWave.s);
                        cx += cell;
                        dist += cell;
                        decay *= stepDecay;
                        r2 += k_r2X;
                        if (r2 >= 1.0)
                            r2 -= 1.0;
                    }
                    stepper.advance();
                    r2Row += k_r2Y;
                    if (r2Row >= 1.0)
                        r2Row -= 1.0;
                }
            }

            const int rightCornerBotStart = std::max(rightCornerTopEnd + 1, straightMaxGy + 1);
            for (int gy = rightCornerBotStart; gy <= innerMaxGy; ++gy) {
                const double cy = (static_cast<double>(gy) + 0.5) * cell;
                const auto rightWave = evalWave(rw + std::clamp(cy - ry, 0.0, rh), time, falloff);
                for (int gx = rightStart; gx <= maxGx; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx >= rRight)
                        testWithWave(gx, gy, cx, cy, rightWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }
        }

        // 3. Bottom band (right -> left)
        const int botCornerRightMin = std::max(minGx, straightMaxGx + 1);
        for (int gx = maxGx; gx >= botCornerRightMin; --gx) {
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

        if (straightMinGx <= straightMaxGx && botOutMin <= maxGy) {
            WaveStepper stepper;
            const double cx0 = (static_cast<double>(straightMaxGx) + 0.5) * cell;
            stepper.init(2.0 * rw + rh - (cx0 - rx), cell, time, falloff);
            const double cy0 = (static_cast<double>(botOutMin) + 0.5) * cell;
            const double d0 = cy0 - rBottom;
            const bool halfCell = std::abs(d0 - 0.5 * cell) < 1e-9;
            double r2Col = fract(static_cast<double>(straightMaxGx) * k_r2X + static_cast<double>(botOutMin) * k_r2Y);
            for (int gx = straightMaxGx; gx >= straightMinGx; --gx) {
                const double cx = (static_cast<double>(gx) + 0.5) * cell;
                const auto colWave = stepper.eval();
                const double stepDecay = fastExpSmall(-cell * colWave.invF);
                double cy = cy0;
                double dist = d0;
                double decay = halfCell ? std::sqrt(stepDecay) : fastExpSmall(-d0 * colWave.invF);
                double r2 = r2Col;
                for (int gy = botOutMin; gy <= maxGy && dist <= 14.5; ++gy) {
                    const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                    const double tone = colWave.amp * decay * edgeTaper;
                    if (tone <= 0.03)
                        break;
                    if (tone > r2 * 0.94 + 0.03)
                        emitDot(gx, gy, cx, cy, colWave.s);
                    cy += cell;
                    dist += cell;
                    decay *= stepDecay;
                    r2 += k_r2Y;
                    if (r2 >= 1.0)
                        r2 -= 1.0;
                }
                stepper.advance();
                r2Col -= k_r2X;
                if (r2Col < 0.0)
                    r2Col += 1.0;
            }
        }

        const int botCornerLeftMax = std::min(botCornerRightMin - 1, straightMinGx - 1);
        for (int gx = botCornerLeftMax; gx >= minGx; --gx) {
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

        // 4. Left band (bottom -> top)
        if (minGx <= leftEnd) {
            const int leftCornerBotMin = std::max(innerMinGy, straightMaxGy + 1);
            for (int gy = innerMaxGy; gy >= leftCornerBotMin; --gy) {
                const double cy = (static_cast<double>(gy) + 0.5) * cell;
                const auto leftWave = evalWave(2.0 * (rw + rh) - std::clamp(cy - ry, 0.0, rh), time, falloff);
                for (int gx = minGx; gx <= leftEnd; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx <= rx)
                        testWithWave(gx, gy, cx, cy, leftWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }

            if (straightMinGy <= straightMaxGy && leftOutMax >= minGx) {
                WaveStepper stepper;
                const double cy0 = (static_cast<double>(straightMaxGy) + 0.5) * cell;
                stepper.init(2.0 * (rw + rh) - (cy0 - ry), cell, time, falloff);
                const double cx0 = (static_cast<double>(leftOutMax) + 0.5) * cell;
                const double d0 = rx - cx0;
                const bool halfCell = std::abs(d0 - 0.5 * cell) < 1e-9;
                double r2Row =
                    fract(static_cast<double>(leftOutMax) * k_r2X + static_cast<double>(straightMaxGy) * k_r2Y);
                for (int gy = straightMaxGy; gy >= straightMinGy; --gy) {
                    const double cy = (static_cast<double>(gy) + 0.5) * cell;
                    const auto leftWave = stepper.eval();
                    const double stepDecay = fastExpSmall(-cell * leftWave.invF);
                    double cx = cx0;
                    double dist = d0;
                    double decay = halfCell ? std::sqrt(stepDecay) : fastExpSmall(-d0 * leftWave.invF);
                    double r2 = r2Row;
                    for (int gx = leftOutMax; gx >= minGx && dist <= 14.5; --gx) {
                        const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                        const double tone = leftWave.amp * decay * edgeTaper;
                        if (tone <= 0.03)
                            break;
                        if (tone > r2 * 0.94 + 0.03)
                            emitDot(gx, gy, cx, cy, leftWave.s);
                        cx -= cell;
                        dist += cell;
                        decay *= stepDecay;
                        r2 -= k_r2X;
                        if (r2 < 0.0)
                            r2 += 1.0;
                    }
                    stepper.advance();
                    r2Row -= k_r2Y;
                    if (r2Row < 0.0)
                        r2Row += 1.0;
                }
            }

            const int leftCornerTopMax = std::min(leftCornerBotMin - 1, straightMinGy - 1);
            for (int gy = leftCornerTopMax; gy >= innerMinGy; --gy) {
                const double cy = (static_cast<double>(gy) + 0.5) * cell;
                const auto leftWave = evalWave(2.0 * (rw + rh) - std::clamp(cy - ry, 0.0, rh), time, falloff);
                for (int gx = minGx; gx <= leftEnd; ++gx) {
                    const double cx = (static_cast<double>(gx) + 0.5) * cell;
                    if (cx <= rx)
                        testWithWave(gx, gy, cx, cy, leftWave);
                    else
                        testExact(gx, gy, cx, cy);
                }
            }
        }
    }
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void FocusGlowParticles::buildRingPointCells(float viewW, float viewH, std::vector<RingPointVertex>& out) const {
    out.clear();
    const double rw = m_stripRect.width();
    const double rh = m_stripRect.height();
    if (rw <= 0.0 || rh <= 0.0 || viewW <= 0.0f || viewH <= 0.0f)
        return;

    const double rx = m_stripRect.x();
    const double ry = m_stripRect.y();
    const double rRight = rx + rw;
    const double rBottom = ry + rh;
    const double hw = rw * 0.5;
    const double hh = rh * 0.5;
    const double rcx = rx + hw;
    const double rcy = ry + hh;

    const double cell = std::max(m_cell, 1.0);
    const double reach = std::max(m_reach, cell);
    const double corner = m_corner;
    const double falloff = std::max(m_falloff, 1.0);
    const double invFMax = 1.0 / (falloff * 1.241);

    const double clipL = std::max(rx - reach, 0.0);
    const double clipT = std::max(ry - reach, 0.0);
    const double clipR = std::min(rRight + reach, static_cast<double>(viewW));
    const double clipB = std::min(rBottom + reach, static_cast<double>(viewH));
    if (clipL >= clipR || clipT >= clipB)
        return;

    const int minGx = static_cast<int>(std::ceil((clipL - 0.5) / cell));
    const int maxGx = static_cast<int>(std::floor((clipR - 0.5) / cell));
    const int minGy = static_cast<int>(std::ceil((clipT - 0.5) / cell));
    const int maxGy = static_cast<int>(std::floor((clipB - 0.5) / cell));
    if (minGx > maxGx || minGy > maxGy)
        return;

    const int innerMinGx = static_cast<int>(std::floor((rx + corner) / cell)) + 1;
    const int innerMaxGx = static_cast<int>(std::floor((rRight - corner) / cell)) - 1;
    const int innerMinGy = static_cast<int>(std::floor((ry + corner) / cell)) + 1;
    const int innerMaxGy = static_cast<int>(std::floor((rBottom - corner) / cell)) - 1;

    const auto est = static_cast<size_t>(2.0 * (rw + rh) / cell * 2.4) + 256;
    if (out.capacity() < est)
        out.reserve(est);

    const auto testCell = [&](int gx, int gy) {
        const double px = static_cast<double>(gx) * cell + 0.5;
        const double py = static_cast<double>(gy) * cell + 0.5;
        const double cx = (static_cast<double>(gx) + 0.5) * cell;
        const double cy = (static_cast<double>(gy) + 0.5) * cell;
        const double dist = outsideSdf(cx - rcx, cy - rcy, hw, hh, corner);
        if (dist < 0.0 || dist > 14.5)
            return;
        const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
        if (edgeTaper <= 0.03)
            return;
        const double order = fract(static_cast<double>(gx) * k_r2X + static_cast<double>(gy) * k_r2Y) * 0.94 + 0.03;
        // Prune ~70% of cells that can never exceed `order` at any time t for gain <= 1.0
        if (edgeTaper <= order || std::exp(-dist * invFMax) * edgeTaper <= order)
            return;
        const double s = alongPerimeter(cx - rx, cy - ry, rw, rh);
        out.push_back(RingPointVertex{
            .x = static_cast<float>(px),
            .y = static_cast<float>(py),
            .s = static_cast<float>(s),
            .d = static_cast<float>(dist),
            .edgeTaper = static_cast<float>(edgeTaper),
            .order = static_cast<float>(order),
        });
    };

    const bool hasVertMid = (innerMinGy <= innerMaxGy && innerMinGx <= innerMaxGx);
    if (!hasVertMid || corner < 0.0) {
        for (int gy = minGy; gy <= maxGy; ++gy) {
            for (int gx = minGx; gx <= maxGx; ++gx)
                testCell(gx, gy);
        }
        return;
    }

    const int topEnd = std::min(maxGy, innerMinGy - 1);
    const int botStart = std::max(minGy, innerMaxGy + 1);
    const int leftEnd = std::min(maxGx, innerMinGx - 1);
    const int rightStart = std::max(minGx, innerMaxGx + 1);

    const double straightLeft = rx + corner;
    const double straightRight = rRight - corner;
    int straightMinGx = std::max(minGx, static_cast<int>(std::ceil(straightLeft / cell - 0.5)));
    while (straightMinGx <= maxGx && (static_cast<double>(straightMinGx) + 0.5) * cell < straightLeft)
        ++straightMinGx;
    int straightMaxGx = std::min(maxGx, static_cast<int>(std::floor(straightRight / cell - 0.5)));
    while (straightMaxGx >= minGx && (static_cast<double>(straightMaxGx) + 0.5) * cell > straightRight)
        --straightMaxGx;

    int topOutMax = std::min(topEnd, static_cast<int>(std::floor(ry / cell - 0.5)));
    while (topOutMax < topEnd &&
           outsideSdf(0.0, (static_cast<double>(topOutMax + 1) + 0.5) * cell - rcy, hw, hh, corner) >= 0.0)
        ++topOutMax;
    while (topOutMax >= minGy &&
           outsideSdf(0.0, (static_cast<double>(topOutMax) + 0.5) * cell - rcy, hw, hh, corner) < 0.0)
        --topOutMax;

    int botOutMin = std::max(botStart, static_cast<int>(std::ceil(rBottom / cell - 0.5)));
    while (botOutMin > botStart &&
           outsideSdf(0.0, (static_cast<double>(botOutMin - 1) + 0.5) * cell - rcy, hw, hh, corner) >= 0.0)
        --botOutMin;
    while (botOutMin <= maxGy &&
           outsideSdf(0.0, (static_cast<double>(botOutMin) + 0.5) * cell - rcy, hw, hh, corner) < 0.0)
        ++botOutMin;

    int leftOutMax = std::min(leftEnd, static_cast<int>(std::floor(rx / cell - 0.5)));
    while (leftOutMax < leftEnd &&
           outsideSdf((static_cast<double>(leftOutMax + 1) + 0.5) * cell - rcx, 0.0, hw, hh, corner) >= 0.0)
        ++leftOutMax;
    while (leftOutMax >= minGx &&
           outsideSdf((static_cast<double>(leftOutMax) + 0.5) * cell - rcx, 0.0, hw, hh, corner) < 0.0)
        --leftOutMax;

    int rightOutMin = std::max(rightStart, static_cast<int>(std::ceil(rRight / cell - 0.5)));
    while (rightOutMin > rightStart &&
           outsideSdf((static_cast<double>(rightOutMin - 1) + 0.5) * cell - rcx, 0.0, hw, hh, corner) >= 0.0)
        --rightOutMin;
    while (rightOutMin <= maxGx &&
           outsideSdf((static_cast<double>(rightOutMin) + 0.5) * cell - rcx, 0.0, hw, hh, corner) < 0.0)
        ++rightOutMin;

    const double stepDecay = std::exp(-cell * invFMax);
    constexpr double k_inv094 = 1.0 / 0.94;
    const int topCornerLeftEnd = std::min(maxGx, straightMinGx - 1);
    const int topCornerRightStart = std::max(topCornerLeftEnd + 1, straightMaxGx + 1);

    // 1. Top band: exact SDF on rounded corners, hoisted per-row geometric decay + incremental R2 on straight span
    for (int gy = minGy; gy <= topEnd; ++gy) {
        for (int gx = minGx; gx <= topCornerLeftEnd; ++gx)
            testCell(gx, gy);
        for (int gx = topCornerRightStart; gx <= maxGx; ++gx)
            testCell(gx, gy);
    }

    if (straightMinGx <= straightMaxGx && topOutMax >= minGy) {
        const double d0 = ry - (static_cast<double>(topOutMax) + 0.5) * cell;
        if (d0 <= 14.5) {
            double dist = d0;
            double decay = std::exp(-d0 * invFMax);
            double r2Start = fract(static_cast<double>(straightMinGx) * k_r2X + static_cast<double>(topOutMax) * k_r2Y);
            const double px0 = static_cast<double>(straightMinGx) * cell + 0.5;
            const double s0 = (static_cast<double>(straightMinGx) + 0.5) * cell - rx;
            for (int gy = topOutMax; gy >= minGy && dist <= 14.5; --gy) {
                const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                const double maxTone = decay * edgeTaper;
                if (maxTone <= 0.03)
                    break;
                const double r2Thresh = (maxTone - 0.03) * k_inv094;
                const auto pyF = static_cast<float>(static_cast<double>(gy) * cell + 0.5);
                const auto dF = static_cast<float>(dist);
                const auto edgeTaperF = static_cast<float>(edgeTaper);
                double px = px0;
                double s = s0;
                double r2 = r2Start;
                for (int gx = straightMinGx; gx <= straightMaxGx; ++gx) {
                    if (r2 < r2Thresh) {
                        out.push_back(RingPointVertex{
                            .x = static_cast<float>(px),
                            .y = pyF,
                            .s = static_cast<float>(s),
                            .d = dF,
                            .edgeTaper = edgeTaperF,
                            .order = static_cast<float>(r2 * 0.94 + 0.03),
                        });
                    }
                    px += cell;
                    s += cell;
                    r2 += k_r2X;
                    if (r2 >= 1.0)
                        r2 -= 1.0;
                }
                dist += cell;
                decay *= stepDecay;
                r2Start -= k_r2Y;
                if (r2Start < 0.0)
                    r2Start += 1.0;
            }
        }
    }

    // 2. Left & right vertical bands (strictly between straightTop and straightBottom -> pure straight columns)
    const int midStartY = std::max(minGy, innerMinGy);
    const int midEndY = std::min(maxGy, innerMaxGy);
    if (midStartY <= midEndY) {
        const double py0 = static_cast<double>(midStartY) * cell + 0.5;
        const double cy0 = (static_cast<double>(midStartY) + 0.5) * cell;

        if (leftOutMax >= minGx) {
            const double d0 = rx - (static_cast<double>(leftOutMax) + 0.5) * cell;
            if (d0 <= 14.5) {
                double dist = d0;
                double decay = std::exp(-d0 * invFMax);
                double r2Start =
                    fract(static_cast<double>(leftOutMax) * k_r2X + static_cast<double>(midStartY) * k_r2Y);
                const double s0 = 2.0 * (rw + rh) - (cy0 - ry);
                for (int gx = leftOutMax; gx >= minGx && dist <= 14.5; --gx) {
                    const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                    const double maxTone = decay * edgeTaper;
                    if (maxTone <= 0.03)
                        break;
                    const double r2Thresh = (maxTone - 0.03) * k_inv094;
                    const auto pxF = static_cast<float>(static_cast<double>(gx) * cell + 0.5);
                    const auto dF = static_cast<float>(dist);
                    const auto edgeTaperF = static_cast<float>(edgeTaper);
                    double py = py0;
                    double s = s0;
                    double r2 = r2Start;
                    for (int gy = midStartY; gy <= midEndY; ++gy) {
                        if (r2 < r2Thresh) {
                            out.push_back(RingPointVertex{
                                .x = pxF,
                                .y = static_cast<float>(py),
                                .s = static_cast<float>(s),
                                .d = dF,
                                .edgeTaper = edgeTaperF,
                                .order = static_cast<float>(r2 * 0.94 + 0.03),
                            });
                        }
                        py += cell;
                        s -= cell;
                        r2 += k_r2Y;
                        if (r2 >= 1.0)
                            r2 -= 1.0;
                    }
                    dist += cell;
                    decay *= stepDecay;
                    r2Start -= k_r2X;
                    if (r2Start < 0.0)
                        r2Start += 1.0;
                }
            }
        }

        if (rightOutMin <= maxGx) {
            const double d0 = (static_cast<double>(rightOutMin) + 0.5) * cell - rRight;
            if (d0 <= 14.5) {
                double dist = d0;
                double decay = std::exp(-d0 * invFMax);
                double r2Start =
                    fract(static_cast<double>(rightOutMin) * k_r2X + static_cast<double>(midStartY) * k_r2Y);
                const double s0 = rw + (cy0 - ry);
                for (int gx = rightOutMin; gx <= maxGx && dist <= 14.5; ++gx) {
                    const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                    const double maxTone = decay * edgeTaper;
                    if (maxTone <= 0.03)
                        break;
                    const double r2Thresh = (maxTone - 0.03) * k_inv094;
                    const auto pxF = static_cast<float>(static_cast<double>(gx) * cell + 0.5);
                    const auto dF = static_cast<float>(dist);
                    const auto edgeTaperF = static_cast<float>(edgeTaper);
                    double py = py0;
                    double s = s0;
                    double r2 = r2Start;
                    for (int gy = midStartY; gy <= midEndY; ++gy) {
                        if (r2 < r2Thresh) {
                            out.push_back(RingPointVertex{
                                .x = pxF,
                                .y = static_cast<float>(py),
                                .s = static_cast<float>(s),
                                .d = dF,
                                .edgeTaper = edgeTaperF,
                                .order = static_cast<float>(r2 * 0.94 + 0.03),
                            });
                        }
                        py += cell;
                        s += cell;
                        r2 += k_r2Y;
                        if (r2 >= 1.0)
                            r2 -= 1.0;
                    }
                    dist += cell;
                    decay *= stepDecay;
                    r2Start += k_r2X;
                    if (r2Start >= 1.0)
                        r2Start -= 1.0;
                }
            }
        }
    }

    // 3. Bottom band: exact SDF on rounded corners, hoisted per-row geometric decay + incremental R2 on straight span
    for (int gy = botStart; gy <= maxGy; ++gy) {
        for (int gx = minGx; gx <= topCornerLeftEnd; ++gx)
            testCell(gx, gy);
        for (int gx = topCornerRightStart; gx <= maxGx; ++gx)
            testCell(gx, gy);
    }

    if (straightMinGx <= straightMaxGx && botOutMin <= maxGy) {
        const double d0 = (static_cast<double>(botOutMin) + 0.5) * cell - rBottom;
        if (d0 <= 14.5) {
            double dist = d0;
            double decay = std::exp(-d0 * invFMax);
            double r2Start = fract(static_cast<double>(straightMinGx) * k_r2X + static_cast<double>(botOutMin) * k_r2Y);
            const double px0 = static_cast<double>(straightMinGx) * cell + 0.5;
            const double s0 = 2.0 * rw + rh - ((static_cast<double>(straightMinGx) + 0.5) * cell - rx);
            for (int gy = botOutMin; gy <= maxGy && dist <= 14.5; ++gy) {
                const double edgeTaper = dist <= 9.5 ? 1.0 : smoothstep(14.5, 9.5, dist);
                const double maxTone = decay * edgeTaper;
                if (maxTone <= 0.03)
                    break;
                const double r2Thresh = (maxTone - 0.03) * k_inv094;
                const auto pyF = static_cast<float>(static_cast<double>(gy) * cell + 0.5);
                const auto dF = static_cast<float>(dist);
                const auto edgeTaperF = static_cast<float>(edgeTaper);
                double px = px0;
                double s = s0;
                double r2 = r2Start;
                for (int gx = straightMinGx; gx <= straightMaxGx; ++gx) {
                    if (r2 < r2Thresh) {
                        out.push_back(RingPointVertex{
                            .x = static_cast<float>(px),
                            .y = pyF,
                            .s = static_cast<float>(s),
                            .d = dF,
                            .edgeTaper = edgeTaperF,
                            .order = static_cast<float>(r2 * 0.94 + 0.03),
                        });
                    }
                    px += cell;
                    s -= cell;
                    r2 += k_r2X;
                    if (r2 >= 1.0)
                        r2 -= 1.0;
                }
                dist += cell;
                decay *= stepDecay;
                r2Start += k_r2Y;
                if (r2Start >= 1.0)
                    r2Start -= 1.0;
            }
        }
    }
}

void FocusGlowParticles::prepareRingPointCells() {
    if (!m_ringPointsCellsDirty)
        return;
    if (m_active || m_gain <= 0.0 || m_gain > 1.0 || m_dotSize > 1.0 || m_ringSettledTicks < 2)
        return;
    const auto viewW = static_cast<float>(width());
    const auto viewH = static_cast<float>(height());
    if (m_stripRect.width() <= 0.0 || m_stripRect.height() <= 0.0 || viewW <= 0.0f || viewH <= 0.0f)
        return;
    buildRingPointCells(viewW, viewH, m_ringPointCells);
    m_ringPointsCellsDirty = false;
    m_ringPointsUploadDirty = true;
}

void FocusGlowParticles::buildFlightVertices() {
    const size_t count = m_particles.size();
    m_flightVertices.resize(count);
    auto* const out = m_flightVertices.data();
    const auto* const pData = m_particles.data();
    const bool hasExtras = m_hasCarry || m_hasScroll;

    if (!hasExtras) {
        for (size_t i = 0; i < count; ++i) {
            const auto& p = pData[i];
            out[i] = FlightVertex{
                .startX = p.startX,
                .startY = p.startY,
                .dx = p.dx,
                .dy = p.dy,
                .arcOffsetX = p.arcOffsetX,
                .arcOffsetY = p.arcOffsetY,
                .delay = p.delay,
                .invDuration = p.invDuration,
                .fadeMode = static_cast<float>(p.fadeMode),
                .initCarryVx = 0.0f,
                .initCarryVy = 0.0f,
                .scrollVecX = 0.0f,
                .scrollVecY = 0.0f,
            };
        }
    } else {
        const auto* const exData = m_extras.data();
        for (size_t i = 0; i < count; ++i) {
            const auto& p = pData[i];
            const auto& ex = exData[i];
            out[i] = FlightVertex{
                .startX = p.startX,
                .startY = p.startY,
                .dx = p.dx,
                .dy = p.dy,
                .arcOffsetX = p.arcOffsetX,
                .arcOffsetY = p.arcOffsetY,
                .delay = p.delay,
                .invDuration = p.invDuration,
                .fadeMode = static_cast<float>(p.fadeMode),
                .initCarryVx = ex.initCarryVx,
                .initCarryVy = ex.initCarryVy,
                .scrollVecX = ex.scrollVecX,
                .scrollVecY = ex.scrollVecY,
            };
        }
    }

    m_flightVerticesDirty = false;
    m_flightUploadDirty = true;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void FocusGlowParticles::stageParticlesAt(float elapsedF) {
    const size_t count = m_particles.size();
    if (count == 0) {
        m_stagedDots.clear();
        m_stageDirty = false;
        return;
    }

    const auto viewW = static_cast<float>(width());
    const auto viewH = static_cast<float>(height());
    const auto sz = static_cast<float>(m_dotSize);
    const bool clipView = viewW > 0.0f && viewH > 0.0f;
    const float pointOff = sz <= 1.0f ? 0.5f : 0.0f;

    m_stagedDots.resize(count);
    auto* const outBase = m_stagedDots.data();
    // NOLINTNEXTLINE(misc-const-correctness): written through below
    auto* out = outBase;

    const auto* const pData = m_particles.data();
    const bool hasCarry = m_hasCarry;
    const bool hasScroll = m_hasScroll;
    constexpr float k_fadeInPreRate = 1.0f / 0.05f;
    constexpr float k_fadeInActRate = 1.0f / 0.07f;

    const auto evalAlpha = [&](const Particle& p, float u) -> float {
        if (p.fadeMode == FadeNone)
            return 1.0f;
        if (p.fadeMode == FadeIn) {
            const float preT = std::min(elapsedF, p.delay);
            const float postT = std::max(0.0f, elapsedF - p.delay);
            return std::min(1.0f, preT * k_fadeInPreRate + postT * k_fadeInActRate);
        }
        return std::max(0.0f, 1.0f - u * 1.8f);
    };

    if (!hasCarry && !hasScroll) {
        // Hot branchless read-only path: zero writes to m_particles; u=0 yields exact (startX, startY)
        for (size_t i = 0; i < count; ++i) {
            const auto& p = pData[i];
            const float u = std::clamp((elapsedF - p.delay) * p.invDuration, 0.0f, 1.0f);
            const float inv = 1.0f - u;
            const float inv2 = inv * inv;
            const float ease = 1.0f - inv2 * inv2 * inv;
            const float spatialEnv = fastSinPi(ease);

            const float x = p.startX + p.dx * ease + p.arcOffsetX * spatialEnv;
            const float y = p.startY + p.dy * ease + p.arcOffsetY * spatialEnv;
            const float alpha = evalAlpha(p, u);

            if (alpha > 0.01f && (!clipView || (x + sz >= 0.0f && y + sz >= 0.0f && x <= viewW && y <= viewH))) {
                *out++ = DotVertex{ .x = fastFloor(x) + pointOff, .y = fastFloor(y) + pointOff, .alpha = alpha };
            }
        }
    } else {
        const auto* const exData = m_extras.data();
        for (size_t i = 0; i < count; ++i) {
            const auto& p = pData[i];
            const float u = std::clamp((elapsedF - p.delay) * p.invDuration, 0.0f, 1.0f);
            const float inv = 1.0f - u;
            const float inv2 = inv * inv;
            const float ease = 1.0f - inv2 * inv2 * inv;
            const float spatialEnv = fastSinPi(ease);

            float x = p.startX + p.dx * ease + p.arcOffsetX * spatialEnv;
            float y = p.startY + p.dy * ease + p.arcOffsetY * spatialEnv;

            const auto& ex = exData[i];
            if (hasCarry) {
                const float mEnv = u * inv2 * 0.07f;
                x += ex.initCarryVx * mEnv;
                y += ex.initCarryVy * mEnv;
            }
            if (hasScroll) {
                const float sEnv = fastSinPi(std::sqrt(u));
                x += ex.scrollVecX * sEnv;
                y += ex.scrollVecY * sEnv;
            }

            const float alpha = evalAlpha(p, u);
            if (alpha > 0.01f && (!clipView || (x + sz >= 0.0f && y + sz >= 0.0f && x <= viewW && y <= viewH))) {
                *out++ = DotVertex{ .x = fastFloor(x) + pointOff, .y = fastFloor(y) + pointOff, .alpha = alpha };
            }
        }
    }

    m_stagedDots.resize(static_cast<size_t>(out - outBase));
    m_stageDirty = false;
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
void FocusGlowParticles::startTransition(
    const QRectF& fromRect, const QRectF& toRect, qreal currentTime, const QPointF& scrollDelta, qreal durationSec) {
    if (toRect.width() <= 0.0 || toRect.height() <= 0.0) {
        clear();
        return;
    }

    const double startT = currentTime >= 0.0 ? static_cast<double>(currentTime) : m_time;
    const double dur = std::clamp(static_cast<double>(durationSec), 0.12, 1.5);
    const double targetT = startT + dur;
    setTargetTime(targetT);

    sampleRingCells(toRect, targetT, m_targetDots);
    if (m_targetDots.empty()) {
        clear();
        return;
    }

    // Target dots are ~99% pre-sorted by clockwise band scan -> O(N) insertion sort
    insertionSort(m_targetDots, [](const SampledDot& a, const SampledDot& b) {
        return a.u < b.u;
    });

    // Determine separation axes between source and target (for facing-edge pairing without inside-out funneling)
    const bool hasFrom = fromRect.width() > 0.0 && fromRect.height() > 0.0;
    const bool apartX =
        hasFrom && (fromRect.right() <= toRect.left() + 36.0 || toRect.right() <= fromRect.left() + 36.0);
    const bool apartY =
        hasFrom && (fromRect.bottom() <= toRect.top() + 36.0 || toRect.bottom() <= fromRect.top() + 36.0);

    // Build source particle pool: either live mid-flight particles (seamless redirect!) or exact cells of fromRect
    m_sources.clear();
    const double toPerim = std::max(2.0 * (toRect.width() + toRect.height()), 1.0);
    const double invToPerim = 1.0 / toPerim;
    bool hasCarry = false;
    bool redirected = false;

    if (m_active && !m_particles.empty()) {
        redirected = true;
        if (m_sources.capacity() < m_particles.size())
            m_sources.reserve(m_particles.size());
        const double invToW = 1.0 / toRect.width();
        const double invToH = 1.0 / toRect.height();
        const auto tNow = static_cast<float>(m_elapsed);
        const float dtSample = std::min(tNow, 0.008f);
        const float tPrev = tNow - dtSample;
        const float invDt = dtSample > 0.0005f ? (1.0f / dtSample) : 0.0f;
        const bool prevCarry = m_hasCarry;
        const bool prevScroll = m_hasScroll;

        const auto evalPosAt = [&](size_t idx, float t, float& outX, float& outY, float& outU) {
            const auto& p = m_particles[idx];
            const float u = std::clamp((t - p.delay) * p.invDuration, 0.0f, 1.0f);
            outU = u;
            const float inv = 1.0f - u;
            const float inv2 = inv * inv;
            const float ease = 1.0f - inv2 * inv2 * inv;
            const float spatialEnv = fastSinPi(ease);
            float x = p.startX + p.dx * ease + p.arcOffsetX * spatialEnv;
            float y = p.startY + p.dy * ease + p.arcOffsetY * spatialEnv;
            if (prevCarry || prevScroll) {
                const auto& ex = m_extras[idx];
                if (prevCarry) {
                    const float mEnv = u * inv2 * 0.07f;
                    x += ex.initCarryVx * mEnv;
                    y += ex.initCarryVy * mEnv;
                }
                if (prevScroll) {
                    const float sEnv = fastSinPi(std::sqrt(u));
                    x += ex.scrollVecX * sEnv;
                    y += ex.scrollVecY * sEnv;
                }
            }
            outX = x;
            outY = y;
        };

        for (size_t i = 0; i < m_particles.size(); ++i) {
            float curX = 0.0f;
            float curY = 0.0f;
            float curU = 0.0f;
            evalPosAt(i, tNow, curX, curY, curU);
            if (m_particles[i].fadeMode == FadeOut && (1.0f - curU * 1.8f) < 0.15f)
                continue;

            float vx = 0.0f;
            float vy = 0.0f;
            if (invDt > 0.0f) {
                float prevX = 0.0f;
                float prevY = 0.0f;
                float prevU = 0.0f;
                evalPosAt(i, tPrev, prevX, prevY, prevU);
                vx = std::clamp((curX - prevX) * invDt, -1800.0f, 1800.0f);
                vy = std::clamp((curY - prevY) * invDt, -1800.0f, 1800.0f);
                if (std::abs(vx) > 0.01f || std::abs(vy) > 0.01f)
                    hasCarry = true;
            }

            const auto px = static_cast<double>(curX);
            const auto py = static_cast<double>(curY);
            const double s = alongPerimeter(px - toRect.x(), py - toRect.y(), toRect.width(), toRect.height());
            const float nx = static_cast<float>(std::clamp((px - toRect.x()) * invToW, 0.0, 1.0));
            const float ny = static_cast<float>(std::clamp((py - toRect.y()) * invToH, 0.0, 1.0));
            const float edgeMidX = 1.0f - std::abs(2.0f * nx - 1.0f);
            const float edgeMidY = 1.0f - std::abs(2.0f * ny - 1.0f);
            m_sources.push_back(SourceEntry{
                .x = curX,
                .y = curY,
                .vx = vx,
                .vy = vy,
                .mappedU = static_cast<float>(s * invToPerim),
                .sideBias = ny - 0.5f,
                .edgeCenter = std::max(edgeMidX, edgeMidY),
            });
        }
    } else if (hasFrom) {
        sampleRingCells(fromRect, startT, m_fromDots);
        if (m_sources.capacity() < m_fromDots.size())
            m_sources.reserve(m_fromDots.size());
        for (const auto& dot : m_fromDots) {
            const auto dnx = static_cast<double>(apartX ? (1.0f - dot.nx) : dot.nx);
            const auto dny = static_cast<double>(apartY ? (1.0f - dot.ny) : dot.ny);
            const double mappedS =
                alongPerimeter(dnx * toRect.width(), dny * toRect.height(), toRect.width(), toRect.height());
            const float edgeMidX = 1.0f - std::abs(2.0f * dot.nx - 1.0f);
            const float edgeMidY = 1.0f - std::abs(2.0f * dot.ny - 1.0f);
            const float ec = std::max(edgeMidX, edgeMidY);
            m_sources.push_back(SourceEntry{
                .x = dot.x,
                .y = dot.y,
                .vx = 0.0f,
                .vy = 0.0f,
                .mappedU = static_cast<float>(mappedS * invToPerim),
                .sideBias = dot.ny - 0.5f,
                .edgeCenter = ec,
            });
        }
    }

    if (m_sources.empty()) {
        clear();
        return;
    }

    const auto srcLess = [](const SourceEntry& a, const SourceEntry& b) {
        return a.mappedU < b.mappedU;
    };
    if (redirected) {
        std::ranges::sort(m_sources, srcLess);
    } else {
        // Non-redirected sources come from clockwise band scan: mirror-reverse if 1 axis flipped, rotate at seam,
        // then O(N) insertion sort
        if (apartX != apartY)
            std::ranges::reverse(m_sources);
        const auto minIt = std::ranges::min_element(m_sources, srcLess);
        if (minIt != m_sources.begin())
            std::ranges::rotate(m_sources, minIt);
        insertionSort(m_sources, srcLess);
    }

    // Scroll impulse: when Hyprland's scrolling layout slides the old window out of the same slot, give the flock
    // a clean, cohesive sweeping arc in the scroll direction before curling onto the new window
    const double rawScrollMag = std::hypot(scrollDelta.x(), scrollDelta.y());
    const double maxKick = std::max(width(), 1200.0) * 0.26;
    if (rawScrollMag > 16.0) {
        const double kickScale = std::min(rawScrollMag * 0.32, maxKick) / rawScrollMag;
        m_scrollKickX = static_cast<float>(scrollDelta.x() * kickScale);
        m_scrollKickY = static_cast<float>(scrollDelta.y() * kickScale);
        m_scrollMag = std::hypot(m_scrollKickX, m_scrollKickY);
    } else {
        m_scrollKickX = 0.0f;
        m_scrollKickY = 0.0f;
        m_scrollMag = 0.0f;
    }

    m_hasCarry = hasCarry;
    m_hasScroll = m_scrollMag > 1.0f;
    const bool needExtras = m_hasCarry || m_hasScroll;
    const float perpX = m_hasScroll ? (-m_scrollKickY / m_scrollMag) : 0.0f;
    const float perpY = m_hasScroll ? (m_scrollKickX / m_scrollMag) : 0.0f;

    // Measure distance range from sources to destination rect for crisp near-edge-first wavefront timing
    float maxDistToTarget = 1.0f;
    float maxTravel = 1.0f;
    const int nTarget = static_cast<int>(m_targetDots.size());
    const int nSource = static_cast<int>(m_sources.size());
    const auto toLeft = static_cast<float>(toRect.left());
    const auto toTop = static_cast<float>(toRect.top());
    const auto toRight = static_cast<float>(toRect.right());
    const auto toBottom = static_cast<float>(toRect.bottom());
    const auto flowSeedF = static_cast<float>(m_flowSeed);
    const CurlField curlField(flowSeedF * 0.3f, flowSeedF);
    const auto& lut = scatterLut();

    const auto maxCount = static_cast<size_t>(nTarget + (nSource > nTarget ? std::min(nSource - nTarget, 600) : 0));
    m_nextParticles.clear();
    m_nextExtras.clear();
    m_metrics.clear();
    if (m_nextParticles.capacity() < maxCount)
        m_nextParticles.reserve(maxCount);
    if (needExtras && m_nextExtras.capacity() < maxCount)
        m_nextExtras.reserve(maxCount);
    if (m_metrics.capacity() < maxCount)
        m_metrics.reserve(maxCount);

    const auto appendParticle = [&](const SourceEntry& src, const SampledDot& dst, int seedIdx, float radScale,
                                    uint32_t fadeMode, float& outTravel) {
        Particle p;
        p.startX = src.x;
        p.startY = src.y;
        p.dx = dst.x - src.x;
        p.dy = dst.y - src.y;

        // Precompute static midpoint curl + organic scatter offset once so advance() never runs sqrt/curl per frame
        const float travel = std::sqrt(p.dx * p.dx + p.dy * p.dy);
        outTravel = travel;
        const float arcAmp = std::clamp(travel * 0.055f + m_scrollMag * 0.045f, 6.0f, 44.0f);
        const float scatterAmp = std::clamp(travel * 0.042f + m_scrollMag * 0.035f, 5.0f, 36.0f);
        float arcX = 0.0f;
        float arcY = 0.0f;
        curlField.eval(0.5f * (src.x + dst.x), 0.5f * (src.y + dst.y), arcX, arcY);
        const auto [cAng, sAng] = lut[hashU32(seedIdx, 1) >> 24u];
        const float rad = radScale > 0.0f ? (0.25f + 0.75f * hash01(seedIdx, 2)) : 1.0f;
        const float rAmp = rad * scatterAmp;
        p.arcOffsetX = arcX * arcAmp + cAng * rAmp;
        p.arcOffsetY = arcY * arcAmp + sAng * rAmp;
        p.fadeMode = fadeMode;
        m_nextParticles.push_back(p);

        if (needExtras) {
            ParticleExtras ex;
            ex.initCarryVx = src.vx;
            ex.initCarryVy = src.vy;
            if (m_hasScroll) {
                const float scrollReach = 0.80f + 0.35f * hash01(seedIdx, 3);
                const float pinch = -src.sideBias * m_scrollMag * 0.28f;
                ex.scrollVecX = m_scrollKickX * scrollReach + perpX * pinch;
                ex.scrollVecY = m_scrollKickY * scrollReach + perpY * pinch;
            }
            m_nextExtras.push_back(ex);
        }
    };

    // Pair every target dot with a source dot via monotone perimeter correspondence
    const int fadeInStride = nTarget > nSource ? std::max(1, nTarget / std::max(1, nTarget - nSource)) : 0;
    const double srcPerTarget = nTarget > 1 ? static_cast<double>(nSource - 1) / static_cast<double>(nTarget - 1) : 0.0;
    for (int i = 0; i < nTarget; ++i) {
        const int si = qRound(static_cast<double>(i) * srcPerTarget);
        const auto& src = m_sources[static_cast<size_t>(std::clamp(si, 0, nSource - 1))];
        const auto& dst = m_targetDots[static_cast<size_t>(i)];
        const uint32_t fadeMode = (fadeInStride > 0 && (i % fadeInStride) == 0) ? FadeIn : FadeNone;

        float travel = 0.0f;
        appendParticle(src, dst, i, 1.0f, fadeMode, travel);
        const float dNear = distToRect(src.x, src.y, toLeft, toTop, toRight, toBottom);
        maxDistToTarget = std::max(maxDistToTarget, dNear);
        maxTravel = std::max(maxTravel, travel);
        m_metrics.push_back(ParticleMetrics{ .travel = travel, .dNear = dNear, .edgeCenter = src.edgeCenter });
    }

    // Keep excess source dots briefly fading out as they begin moving so takeoff never drops dots abruptly
    if (nSource > nTarget) {
        const int excess = nSource - nTarget;
        const int step = std::max(1, nSource / excess);
        const auto cap = static_cast<size_t>(nTarget + std::min(excess, 600));
        const double targetPerSrc = static_cast<double>(nTarget - 1) / static_cast<double>(std::max(1, nSource - 1));
        for (int i = 0; i < nSource && m_nextParticles.size() < cap; i += step) {
            const int ti = std::clamp(qRound(static_cast<double>(i) * targetPerSrc), 0, nTarget - 1);
            float travel = 0.0f;
            const auto& src = m_sources[static_cast<size_t>(i)];
            appendParticle(src, m_targetDots[static_cast<size_t>(ti)], i + 4096, 0.0f, FadeOut, travel);
            m_metrics.push_back(ParticleMetrics{
                .travel = travel,
                .dNear = distToRect(src.x, src.y, toLeft, toTop, toRight, toBottom),
                .edgeCenter = src.edgeCenter,
            });
        }
    }

    // Assign wavefront launch delays & per-particle durations so everything lands crisply within dur
    const bool scrollWave = m_scrollMag > 24.0f;
    const float scrollDirX = scrollWave ? (m_scrollKickX / m_scrollMag) : 0.0f;
    const float scrollDirY = scrollWave ? (m_scrollKickY / m_scrollMag) : 0.0f;

    float minProj = 1e9f;
    float maxProj = -1e9f;
    if (scrollWave) {
        for (const auto& p : m_nextParticles) {
            const float proj = p.startX * scrollDirX + p.startY * scrollDirY;
            minProj = std::min(minProj, proj);
            maxProj = std::max(maxProj, proj);
        }
    }
    const float invProjSpan = 1.0f / std::max(maxProj - minProj, 1.0f);
    const float invMaxDist = 1.0f / maxDistToTarget;
    const float invMaxTravel = 1.0f / maxTravel;
    const auto durF = static_cast<float>(dur);
    const float minFlight = durF * (scrollWave ? 0.62f : 0.44f);
    const bool useScrollProj = scrollWave && maxDistToTarget < 120.0f;

    m_maxEnd = 0.0;
    const size_t totalParticles = m_nextParticles.size();
    for (size_t i = 0; i < totalParticles; ++i) {
        auto& p = m_nextParticles[i];
        const auto& m = m_metrics[i];
        const int idxI = static_cast<int>(i);
        const float jitter = hash01(idxI, 4);

        const float waveNorm =
            useScrollProj
                ? std::clamp((p.startX * scrollDirX + p.startY * scrollDirY - minProj) * invProjSpan, 0.0f, 1.0f)
                : std::clamp(m.dNear * invMaxDist, 0.0f, 1.0f);

        // Gentle parabolic bow along the far edge + organic dispersion stagger so the border breaks up and rearranges
        const float centerBow = (waveNorm > 0.55f) ? m.edgeCenter : 0.0f;
        const float delay = durF * (0.24f * waveNorm + 0.06f * centerBow + 0.055f * jitter);
        const float distFrac = std::clamp(m.travel * invMaxTravel, 0.0f, 1.0f);
        const float durJitter = 0.90f + 0.20f * hash01(idxI, 5);
        const float maxFlight = std::max(durF - delay, 0.10f);
        const float baseFlight = minFlight + (maxFlight - minFlight) * (0.30f + 0.70f * distFrac);
        const float flight = std::clamp(baseFlight * durJitter, 0.10f, maxFlight);

        p.delay = delay;
        p.invDuration = 1.0f / flight;
        m_maxEnd = std::max(m_maxEnd, static_cast<double>(delay + flight));
    }

    m_particles.swap(m_nextParticles);
    m_extras.swap(m_nextExtras);
    m_elapsed = 0.0;
    m_firstTick = true;
    m_flowSeed = std::fmod(m_flowSeed + 2.399963229728653, 628.31853);
    if (m_dotSize <= 1.0) {
        m_stageDirty = false;
        buildFlightVertices();
    } else {
        m_flightVerticesDirty = true;
        m_flightUploadDirty = false;
        stageParticlesAt(0.0f);
    }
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

    if (m_elapsed >= m_maxEnd) {
        m_time = static_cast<double>(m_targetTime);
        m_particles.clear();
        m_extras.clear();
        m_stagedDots.clear();
        m_flightVertices.clear();
        m_stageDirty = false;
        m_flightVerticesDirty = false;
        m_flightUploadDirty = false;
        setActive(false);
        prepareRingPointCells();
        update();
        emit finished();
        return;
    }

    if (m_dotSize > 1.0)
        stageParticlesAt(static_cast<float>(m_elapsed));
    update();
}

void FocusGlowParticles::clear() {
    const bool had = m_active || !m_particles.empty();
    m_particles.clear();
    m_extras.clear();
    m_stagedDots.clear();
    m_flightVertices.clear();
    m_stageDirty = false;
    m_flightVerticesDirty = false;
    m_flightUploadDirty = false;
    m_elapsed = 0.0;
    m_maxEnd = 0.0;
    m_hasCarry = false;
    m_hasScroll = false;
    setActive(false);
    prepareRingPointCells();
    if (had)
        update();
}

// NOLINTNEXTLINE(readability-function-cognitive-complexity)
QSGNode* FocusGlowParticles::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    auto* root = static_cast<FocusGlowRootNode*>(oldNode);

    if (!root) {
        root = new FocusGlowRootNode;

        auto* ringNode = new QSGGeometryNode;
        // 8 non-overlapping quads (4 tight outer strips + 4 tiny rounded-corner quads)
        auto* ringGeom =
            new QSGGeometry(QSGGeometry::defaultAttributes_Point2D(), 32, 48, QSGGeometry::UnsignedShortType);
        ringGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        ringGeom->setVertexDataPattern(QSGGeometry::DynamicPattern);
        ringGeom->setIndexDataPattern(QSGGeometry::StaticPattern);
        // NOLINTNEXTLINE(misc-const-correctness): written through below
        auto* rIdx = ringGeom->indexDataAsUShort();
        for (quint16 q = 0; q < 8; ++q) {
            const quint16 b = q * 4;
            *rIdx++ = b;
            *rIdx++ = b + 1;
            *rIdx++ = b + 2;
            *rIdx++ = b + 1;
            *rIdx++ = b + 3;
            *rIdx++ = b + 2;
        }
        ringGeom->markIndexDataDirty();
        ringNode->setGeometry(ringGeom);
        ringNode->setFlag(QSGNode::OwnsGeometry);

        auto* ringMat = new RingMaterial;
        ringMat->setFlag(QSGMaterial::Blending);
        ringNode->setMaterial(ringMat);
        ringNode->setFlag(QSGNode::OwnsMaterial);
        ringNode->setFlag(QSGNode::OwnedByParent, false);
        root->ringNode = ringNode;

        auto* ringPointsNode = new QSGGeometryNode;
        auto* rpGeom = new QSGGeometry(ringPointAttributes(), 0, 0, QSGGeometry::UnsignedIntType);
        rpGeom->setDrawingMode(QSGGeometry::DrawPoints);
        rpGeom->setVertexDataPattern(QSGGeometry::StaticPattern);
        ringPointsNode->setGeometry(rpGeom);
        ringPointsNode->setFlag(QSGNode::OwnsGeometry);

        auto* rpMat = new RingPointsMaterial;
        rpMat->setFlag(QSGMaterial::Blending);
        ringPointsNode->setMaterial(rpMat);
        ringPointsNode->setFlag(QSGNode::OwnsMaterial);
        ringPointsNode->setFlag(QSGNode::OwnedByParent, false);
        root->ringPointsNode = ringPointsNode;

        auto* particleFlightNode = new QSGGeometryNode;
        auto* fpGeom = new QSGGeometry(flightAttributes(), 0, 0, QSGGeometry::UnsignedIntType);
        fpGeom->setDrawingMode(QSGGeometry::DrawPoints);
        fpGeom->setVertexDataPattern(QSGGeometry::StaticPattern);
        particleFlightNode->setGeometry(fpGeom);
        particleFlightNode->setFlag(QSGNode::OwnsGeometry);

        auto* fpMat = new ParticleFlightMaterial;
        fpMat->setFlag(QSGMaterial::Blending);
        fpMat->setFlag(QSGMaterial::RequiresFullMatrix);
        particleFlightNode->setMaterial(fpMat);
        particleFlightNode->setFlag(QSGNode::OwnsMaterial);
        particleFlightNode->setFlag(QSGNode::OwnedByParent, false);
        root->particleFlightNode = particleFlightNode;

        auto* particleNode = new QSGGeometryNode;
        auto* pGeom = new QSGGeometry(dotAttributes(), 0, 0, QSGGeometry::UnsignedIntType);
        pGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        pGeom->setVertexDataPattern(QSGGeometry::StreamPattern);
        pGeom->setIndexDataPattern(QSGGeometry::StaticPattern);
        particleNode->setGeometry(pGeom);
        particleNode->setFlag(QSGNode::OwnsGeometry);

        auto* pMat = new ParticleMaterial;
        pMat->setFlag(QSGMaterial::Blending);
        particleNode->setMaterial(pMat);
        particleNode->setFlag(QSGNode::OwnsMaterial);
        particleNode->setFlag(QSGNode::OwnedByParent, false);
        root->particleNode = particleNode;

        m_inkDirty = true;
        m_ringGeomDirty = true;
        m_ringPointsUploadDirty = true;
        m_flightUploadDirty = !m_particles.empty();
        m_lastVertexDots = 0;
    }

    const auto viewW = static_cast<float>(width());
    const auto viewH = static_cast<float>(height());

    // 1. Resting ring: vertex-evaluated DrawPoints once stripRect settles (100% SIMD occupancy, ~38x fewer fragments),
    //    falling back to tight 8-quad fragment shader while gliding during resize or when dotSize > 1
    const bool showRing = !m_active && m_gain > 0.0 && m_stripRect.width() > 0.0 && m_stripRect.height() > 0.0 &&
                          viewW > 0.0f && viewH > 0.0f;
    if (!showRing) {
        root->setRingAttached(false);
        root->setRingPointsAttached(false);
    } else if (m_dotSize <= 1.0 && m_gain <= 1.0 && m_ringSettledTicks >= 2) {
        root->setRingAttached(false);
        auto* rpNode = root->ringPointsNode;
        auto* rpGeom = rpNode->geometry();
        if (m_ringPointsCellsDirty) {
            buildRingPointCells(viewW, viewH, m_ringPointCells);
            m_ringPointsCellsDirty = false;
            m_ringPointsUploadDirty = true;
        }
        if (m_ringPointsUploadDirty) {
            const int nCells = static_cast<int>(m_ringPointCells.size());
            if (rpGeom->vertexCount() != nCells)
                rpGeom->allocate(nCells, 0);
            if (nCells > 0) {
                std::memcpy(rpGeom->vertexData(), m_ringPointCells.data(),
                    static_cast<size_t>(nCells) * sizeof(RingPointVertex));
            }
            rpGeom->markVertexDataDirty();
            rpNode->markDirty(QSGNode::DirtyGeometry);
            m_ringPointsUploadDirty = false;
        }
        if (rpGeom->vertexCount() == 0) {
            root->setRingPointsAttached(false);
        } else {
            auto* rpMat = static_cast<RingPointsMaterial*>(rpNode->material());
            rpMat->uniforms.time = static_cast<float>(m_time);
            rpMat->uniforms.gain = static_cast<float>(m_gain);
            rpMat->uniforms.falloff = static_cast<float>(m_falloff);
            writePremulColor(m_ink, rpMat->uniforms.ink);
            rpNode->markDirty(QSGNode::DirtyMaterial);
            root->setRingPointsAttached(true);
        }
    } else {
        root->setRingPointsAttached(false);
        auto* ringNode = root->ringNode;
        auto* ringGeom = ringNode->geometry();
        if (m_ringGeomDirty) {
            const auto sx = static_cast<float>(m_stripRect.x());
            const auto sy = static_cast<float>(m_stripRect.y());
            const auto sw = static_cast<float>(m_stripRect.width());
            const auto sh = static_cast<float>(m_stripRect.height());
            const auto reach = static_cast<float>(m_reach);
            const auto corner = static_cast<float>(m_corner);
            const float cellF = static_cast<float>(std::max(m_cell, 1.0));
            const float dotF = static_cast<float>(std::max(m_dotSize, 1.0));

            const float inTL = std::min(std::max(0.0f, dotF - 0.5f * cellF), corner);
            const float inBR = std::min(0.5f * cellF, corner);
            auto* rv = ringGeom->vertexDataAsPoint2D();

            if (sw > corner * 2.0f + inBR && sh > corner * 2.0f + inBR) {
                const float sideH = std::max(sh - inTL - inBR, 0.0f);
                const float cWLeft = std::max(corner, 0.0f);
                const float cWRight = std::max(corner - inBR + inTL, 0.0f);
                const float cHTop = std::max(corner, 0.0f);
                const float cHBot = std::max(corner - inBR + inTL, 0.0f);

                writeClippedQuad(rv + 0, sx - reach, sy - reach, sw + reach * 2.0f, reach + inTL, viewW, viewH);
                writeClippedQuad(rv + 4, sx - reach, sy + sh - inBR, sw + reach * 2.0f, reach + inBR, viewW, viewH);
                writeClippedQuad(rv + 8, sx - reach, sy + inTL, reach + inTL, sideH, viewW, viewH);
                writeClippedQuad(rv + 12, sx + sw - inBR, sy + inTL, reach + inBR, sideH, viewW, viewH);

                writeClippedQuad(rv + 16, sx + inTL, sy + inTL, cWLeft, cHTop, viewW, viewH);
                writeClippedQuad(rv + 20, sx + sw - corner - inTL, sy + inTL, cWRight, cHTop, viewW, viewH);
                writeClippedQuad(rv + 24, sx + inTL, sy + sh - corner - inTL, cWLeft, cHBot, viewW, viewH);
                writeClippedQuad(
                    rv + 28, sx + sw - corner - inTL, sy + sh - corner - inTL, cWRight, cHBot, viewW, viewH);
            } else {
                const float sideH = std::max(sh - corner * 2.0f, 1.0f);
                writeClippedQuad(rv + 0, sx - reach, sy - reach, sw + reach * 2.0f, reach + corner, viewW, viewH);
                writeClippedQuad(rv + 4, sx - reach, sy + sh - corner, sw + reach * 2.0f, reach + corner, viewW, viewH);
                writeClippedQuad(rv + 8, sx - reach, sy + corner, reach + corner, sideH, viewW, viewH);
                writeClippedQuad(rv + 12, sx + sw - corner, sy + corner, reach + corner, sideH, viewW, viewH);
                writeEmptyQuad(rv + 16);
                writeEmptyQuad(rv + 20);
                writeEmptyQuad(rv + 24);
                writeEmptyQuad(rv + 28);
            }

            ringGeom->markVertexDataDirty();
            ringNode->markDirty(QSGNode::DirtyGeometry);
            m_ringGeomDirty = false;
        }

        auto* rMat = static_cast<RingMaterial*>(ringNode->material());
        rMat->uniforms.time = static_cast<float>(m_time);
        rMat->uniforms.gain = static_cast<float>(m_gain);
        rMat->uniforms.cell = static_cast<float>(m_cell);
        rMat->uniforms.dotSize = static_cast<float>(m_dotSize);
        rMat->uniforms.corner = static_cast<float>(m_corner);
        rMat->uniforms.falloff = static_cast<float>(m_falloff);
        rMat->uniforms.pad0 = 0.0f;
        rMat->uniforms.now[0] = static_cast<float>(m_stripRect.x());
        rMat->uniforms.now[1] = static_cast<float>(m_stripRect.y());
        rMat->uniforms.now[2] = static_cast<float>(m_stripRect.width());
        rMat->uniforms.now[3] = static_cast<float>(m_stripRect.height());
        writePremulColor(m_ink, rMat->uniforms.ink);
        ringNode->markDirty(QSGNode::DirtyMaterial);
        root->setRingAttached(true);
    }

    // 2. Flying particles: GPU-evaluated DrawPoints (static VBO uploaded once per startTransition()) when dotSize <= 1,
    //    falling back to CPU-staged indexed quads when dotSize > 1
    if (!m_active || m_particles.empty() || viewW <= 0.0f || viewH <= 0.0f) {
        root->setParticleFlightAttached(false);
        root->setParticleAttached(false);
        return root;
    }

    const auto sz = static_cast<float>(m_dotSize);
    if (sz <= 1.0f) {
        root->setParticleAttached(false);
        auto* fpNode = root->particleFlightNode;
        auto* fpGeom = fpNode->geometry();
        if (m_flightVerticesDirty || m_flightVertices.size() != m_particles.size())
            buildFlightVertices();
        if (m_flightUploadDirty) {
            const int nParticles = static_cast<int>(m_flightVertices.size());
            if (fpGeom->vertexCount() != nParticles)
                fpGeom->allocate(nParticles, 0);
            if (nParticles > 0) {
                std::memcpy(fpGeom->vertexData(), m_flightVertices.data(),
                    static_cast<size_t>(nParticles) * sizeof(FlightVertex));
            }
            fpGeom->markVertexDataDirty();
            fpNode->markDirty(QSGNode::DirtyGeometry);
            m_flightUploadDirty = false;
        }
        if (fpGeom->vertexCount() == 0) {
            root->setParticleFlightAttached(false);
            return root;
        }
        auto* fpMat = static_cast<ParticleFlightMaterial*>(fpNode->material());
        fpMat->uniforms.elapsed = static_cast<float>(m_elapsed);
        fpMat->uniforms.hasCarry = m_hasCarry ? 1.0f : 0.0f;
        fpMat->uniforms.hasScroll = m_hasScroll ? 1.0f : 0.0f;
        writePremulColor(m_ink, fpMat->uniforms.ink);
        fpNode->markDirty(QSGNode::DirtyMaterial);
        root->setParticleFlightAttached(true);
        return root;
    }

    root->setParticleFlightAttached(false);
    auto* particleNode = root->particleNode;

    if (m_stageDirty)
        stageParticlesAt(static_cast<float>(m_elapsed));

    const int visibleCount = static_cast<int>(m_stagedDots.size());
    if (visibleCount == 0) {
        root->setParticleAttached(false);
        return root;
    }

    if (m_inkDirty || !root->particleAttached) {
        auto* pMat = static_cast<ParticleMaterial*>(particleNode->material());
        pMat->uniforms.elapsed = 0.0f;
        pMat->uniforms.hasCarry = 0.0f;
        pMat->uniforms.hasScroll = 0.0f;
        writePremulColor(m_ink, pMat->uniforms.ink);
        particleNode->markDirty(QSGNode::DirtyMaterial);
        m_inkDirty = false;
    }

    auto* pGeom = particleNode->geometry();
    if (visibleCount != m_lastVertexDots) {
        pGeom->allocate(visibleCount * 4, visibleCount * 6);
        // NOLINTNEXTLINE(misc-const-correctness): written through below
        auto* idx = pGeom->indexDataAsUInt();
        for (int i = 0; i < visibleCount; ++i) {
            const uint32_t base = static_cast<uint32_t>(i) * 4u;
            *idx++ = base;
            *idx++ = base + 1u;
            *idx++ = base + 2u;
            *idx++ = base + 1u;
            *idx++ = base + 3u;
            *idx++ = base + 2u;
        }
        pGeom->markIndexDataDirty();
        m_lastVertexDots = visibleCount;
    }
    // NOLINTNEXTLINE(misc-const-correctness): written through below
    auto* v = static_cast<DotVertex*>(pGeom->vertexData());
    for (const auto& dot : m_stagedDots) {
        const float x0 = dot.x;
        const float y0 = dot.y;
        const float x1 = x0 + sz;
        const float y1 = y0 + sz;
        const float a = dot.alpha;

        *v++ = DotVertex{ .x = x0, .y = y0, .alpha = a };
        *v++ = DotVertex{ .x = x1, .y = y0, .alpha = a };
        *v++ = DotVertex{ .x = x0, .y = y1, .alpha = a };
        *v++ = DotVertex{ .x = x1, .y = y1, .alpha = a };
    }

    pGeom->markVertexDataDirty();
    particleNode->markDirty(QSGNode::DirtyGeometry);
    root->setParticleAttached(true);
    return root;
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
    if (m_active || m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::cell() const {
    return m_cell;
}

void FocusGlowParticles::setCell(qreal cell) {
    if (qFuzzyCompare(m_cell, cell))
        return;
    m_cell = cell;
    m_ringGeomDirty = true;
    m_ringPointsCellsDirty = true;
    prepareRingPointCells();
    emit cellChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::dotSize() const {
    return m_dotSize;
}

void FocusGlowParticles::setDotSize(qreal dotSize) {
    if (qFuzzyCompare(m_dotSize, dotSize))
        return;
    m_dotSize = dotSize;
    m_ringGeomDirty = true;
    m_ringPointsCellsDirty = true;
    if (m_active) {
        if (m_dotSize <= 1.0) {
            m_flightVerticesDirty = true;
            buildFlightVertices();
        } else {
            m_stageDirty = true;
        }
    }
    prepareRingPointCells();
    emit dotSizeChanged();
    if (m_active || m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::corner() const {
    return m_corner;
}

void FocusGlowParticles::setCorner(qreal corner) {
    if (qFuzzyCompare(m_corner, corner))
        return;
    m_corner = corner;
    m_ringGeomDirty = true;
    m_ringPointsCellsDirty = true;
    prepareRingPointCells();
    emit cornerChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::falloff() const {
    return m_falloff;
}

void FocusGlowParticles::setFalloff(qreal falloff) {
    if (qFuzzyCompare(m_falloff, falloff))
        return;
    m_falloff = falloff;
    m_ringPointsCellsDirty = true;
    prepareRingPointCells();
    emit falloffChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::reach() const {
    return m_reach;
}

void FocusGlowParticles::setReach(qreal reach) {
    if (qFuzzyCompare(m_reach, reach))
        return;
    m_reach = reach;
    m_ringGeomDirty = true;
    m_ringPointsCellsDirty = true;
    prepareRingPointCells();
    emit reachChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

QRectF FocusGlowParticles::stripRect() const {
    return m_stripRect;
}

void FocusGlowParticles::setStripRect(const QRectF& rect) {
    if (m_stripRect == rect)
        return;
    m_stripRect = rect;
    m_ringGeomDirty = true;
    m_ringPointsCellsDirty = true;
    m_ringSettledTicks = 0;
    syncShimmerTimer();
    emit stripRectChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

qreal FocusGlowParticles::gain() const {
    return m_gain;
}

void FocusGlowParticles::setGain(qreal gain) {
    if (qFuzzyCompare(m_gain, gain))
        return;
    const bool wasVisible = m_gain > 0.0;
    m_gain = gain;
    syncShimmerTimer();
    prepareRingPointCells();
    emit gainChanged();
    if (!m_active && (wasVisible || m_gain > 0.0))
        update();
}

bool FocusGlowParticles::shimmerPaused() const {
    return m_shimmerPaused;
}

void FocusGlowParticles::setShimmerPaused(bool paused) {
    if (m_shimmerPaused == paused)
        return;
    m_shimmerPaused = paused;
    syncShimmerTimer();
    emit shimmerPausedChanged();
}

qreal FocusGlowParticles::time() const {
    return static_cast<qreal>(m_time);
}

void FocusGlowParticles::setTime(qreal time) {
    if (qFuzzyCompare(m_time, static_cast<double>(time)))
        return;
    m_time = static_cast<double>(time);
    if (!m_active && m_gain > 0.0 && m_ringSettledTicks < 2)
        ++m_ringSettledTicks;
    prepareRingPointCells();
    emit timeChanged();
    if (!m_active && m_gain > 0.0)
        update();
}

bool FocusGlowParticles::active() const {
    return m_active;
}

void FocusGlowParticles::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    syncShimmerTimer();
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
