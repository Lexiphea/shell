#include "visualiserbars.hpp"

#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgmaterial.h>
#include <qsgmaterialshader.h>
#include <qsgnode.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace caelestia::shell::components {

using Qt::StringLiterals::operator""_s;

namespace {

struct VisualiserVertex {
    float x;
    float y;
    float localX;
    float localY;
    float barHeight;
    float radius;
};

static_assert(sizeof(VisualiserVertex) == 24);

const QSGGeometry::AttributeSet& visualiserAttributes() {
    static const QSGGeometry::Attribute k_attrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 2, QSGGeometry::FloatType, false),
        QSGGeometry::Attribute::create(2, 2, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet k_set = {
        .count = 3,
        .stride = sizeof(VisualiserVertex),
        .attributes = k_attrs,
    };
    return k_set;
}

// Matches std140 layout in visualiserbars.vert/.frag starting at byte offset 68 (after qt_Matrix + qt_Opacity)
struct VisualiserUniforms {
    float dpr;
    float barWidth;
    float maxBarHeight;
    float primaryColor[4];
    float secondaryColor[4];
};

static_assert(sizeof(VisualiserUniforms) == 44);

void writePremulColor(const QColor& c, float out[4]) {
    const auto a = c.alphaF();
    out[0] = c.redF() * a;
    out[1] = c.greenF() * a;
    out[2] = c.blueF() * a;
    out[3] = a;
}

class VisualiserMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        const auto c =
            // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
            std::memcmp(&uniforms, &static_cast<const VisualiserMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    VisualiserUniforms uniforms{};
};

class VisualiserShader : public QSGMaterialShader {
public:
    VisualiserShader() {
        setShaderFileName(VertexStage, u":/shaders/visualiserbars.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/shaders/visualiserbars.frag.qsb"_s);
    }

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override {
        QByteArray* const buf = state.uniformData();
        Q_ASSERT(buf->size() >= 112);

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
        const auto& u = static_cast<VisualiserMaterial*>(newMaterial)->uniforms;
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(VisualiserUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(VisualiserUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* VisualiserMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new VisualiserShader;
}

} // namespace

VisualiserBars::VisualiserBars(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

void VisualiserBars::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

void VisualiserBars::advance(qreal dt) {
    if (m_displayValues.isEmpty() || m_settled)
        return;

    // dt is in seconds (from FrameAnimation.frameTime), convert to ms
    const qreal dtMs = dt * 1000.0;
    const qreal tau = m_animationDuration / 3.0;
    const qreal alpha = 1.0 - std::exp(-dtMs / tau);

    bool allSettled = true;

    for (qsizetype i = 0; i < m_displayValues.size(); ++i) {
        const double diff = m_targetValues[i] - m_displayValues[i];

        if (std::abs(diff) > 0.001) {
            m_displayValues[i] += diff * alpha;
            allSettled = false;
        } else {
            m_displayValues[i] = m_targetValues[i];
        }
    }

    update();

    if (allSettled && !m_settled) {
        m_settled = true;
        emit settledChanged();
    }
}

QSGNode* VisualiserBars::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) {
    Q_UNUSED(data);

    const auto count = m_displayValues.size();
    const qreal w = width();
    const qreal h = height();
    if (count == 0 || w <= 0 || h <= 0) {
        delete oldNode;
        return nullptr;
    }

    const qreal sideWidth = w * 0.4;
    const qreal slotWidth = sideWidth / static_cast<qreal>(count);
    const qreal barWidth = slotWidth - m_spacing;
    const qreal maxBarHeight = h * 0.4;

    if (barWidth <= 0 || maxBarHeight <= 0) {
        delete oldNode;
        return nullptr;
    }

    // Count visible bars (both sides mirror m_displayValues)
    int visiblePerSide = 0;
    for (qsizetype i = 0; i < count; ++i) {
        if (m_displayValues[i] > 0.0)
            ++visiblePerSide;
    }

    const int totalBars = visiblePerSide * 2;
    if (totalBars == 0) {
        delete oldNode;
        return nullptr;
    }

    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    const int vertexCount = totalBars * 4;
    const int indexCount = totalBars * 6;

    if (!node) {
        node = new QSGGeometryNode;
        auto* const geometry =
            new QSGGeometry(visualiserAttributes(), vertexCount, indexCount, QSGGeometry::UnsignedShortType);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* const material = new VisualiserMaterial;
        material->setFlag(QSGMaterial::Blending);
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
    } else if (node->geometry()->vertexCount() != vertexCount || node->geometry()->indexCount() != indexCount) {
        node->geometry()->allocate(vertexCount, indexCount);
    }

    const auto dpr = window() ? static_cast<float>(window()->effectiveDevicePixelRatio()) : 1.0f;
    const float aaPad = 1.0f / std::max(dpr, 1.0f);
    const auto bw = static_cast<float>(barWidth);
    const auto hf = static_cast<float>(h);

    auto* const verts = static_cast<VisualiserVertex*>(node->geometry()->vertexData());
    auto* const indices = node->geometry()->indexDataAsUShort();

    int barIdx = 0;
    const auto emitSide = [&](bool rightSide) {
        const qreal sideOffset = rightSide ? w * 0.6 : 0.0;
        for (qsizetype i = 0; i < count; ++i) {
            const qsizetype valueIndex = rightSide ? i : (count - i - 1);
            const qreal value = std::clamp(m_displayValues[valueIndex], 0.0, 1.0);
            const qreal barHeight = value * maxBarHeight;
            if (barHeight <= 0.0)
                continue;

            const auto x = static_cast<float>(static_cast<qreal>(i) * slotWidth + sideOffset);
            const auto bh = static_cast<float>(barHeight);
            const float y = hf - bh;
            const auto r = static_cast<float>(std::min({ m_rounding, barWidth / 2.0, barHeight }));

            const float x0 = x - aaPad;
            const float x1 = x + bw + aaPad;
            const float y0 = y - aaPad;
            const float y1 = hf;

            const auto base = static_cast<quint16>(barIdx * 4);
            verts[base + 0] = { .x = x0, .y = y0, .localX = -aaPad, .localY = -aaPad, .barHeight = bh, .radius = r };
            verts[base + 1] = {
                .x = x1,
                .y = y0,
                .localX = bw + aaPad,
                .localY = -aaPad,
                .barHeight = bh,
                .radius = r,
            };
            verts[base + 2] = { .x = x0, .y = y1, .localX = -aaPad, .localY = bh, .barHeight = bh, .radius = r };
            verts[base + 3] = { .x = x1, .y = y1, .localX = bw + aaPad, .localY = bh, .barHeight = bh, .radius = r };

            const int ibase = barIdx * 6;
            indices[ibase + 0] = base + 0;
            indices[ibase + 1] = base + 1;
            indices[ibase + 2] = base + 2;
            indices[ibase + 3] = base + 2;
            indices[ibase + 4] = base + 1;
            indices[ibase + 5] = base + 3;
            ++barIdx;
        }
    };

    emitSide(false);
    emitSide(true);

    VisualiserUniforms u{};
    u.dpr = dpr;
    u.barWidth = bw;
    u.maxBarHeight = static_cast<float>(maxBarHeight);
    writePremulColor(m_primaryColor, u.primaryColor);
    writePremulColor(m_secondaryColor, u.secondaryColor);

    static_cast<VisualiserMaterial*>(node->material())->uniforms = u;
    node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return node;
}

QVector<double> VisualiserBars::values() const {
    return m_targetValues;
}

void VisualiserBars::setValues(const QVector<double>& values) {
    m_targetValues = values;

    if (m_displayValues.size() != values.size()) {
        m_displayValues.resize(values.size(), 0.0);
    }

    if (m_settled) {
        m_settled = false;
        emit settledChanged();
    }

    emit valuesChanged();
}

bool VisualiserBars::settled() const {
    return m_settled;
}

QColor VisualiserBars::primaryColor() const {
    return m_primaryColor;
}

void VisualiserBars::setPrimaryColor(const QColor& color) {
    if (m_primaryColor == color)
        return;
    m_primaryColor = color;
    emit primaryColorChanged();
    update();
}

QColor VisualiserBars::secondaryColor() const {
    return m_secondaryColor;
}

void VisualiserBars::setSecondaryColor(const QColor& color) {
    if (m_secondaryColor == color)
        return;
    m_secondaryColor = color;
    emit secondaryColorChanged();
    update();
}

qreal VisualiserBars::rounding() const {
    return m_rounding;
}

void VisualiserBars::setRounding(qreal rounding) {
    if (qFuzzyCompare(m_rounding, rounding))
        return;
    m_rounding = rounding;
    emit roundingChanged();
    update();
}

qreal VisualiserBars::spacing() const {
    return m_spacing;
}

void VisualiserBars::setSpacing(qreal spacing) {
    if (qFuzzyCompare(m_spacing, spacing))
        return;
    m_spacing = spacing;
    emit spacingChanged();
    update();
}

int VisualiserBars::animationDuration() const {
    return m_animationDuration;
}

void VisualiserBars::setAnimationDuration(int duration) {
    if (m_animationDuration == duration)
        return;
    m_animationDuration = duration;
    emit animationDurationChanged();
}

} // namespace caelestia::shell::components
