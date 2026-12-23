#include "sparklineitem.hpp"

#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgmaterial.h>
#include <qsgmaterialshader.h>
#include <qsgnode.h>
#include <qsgvertexcolormaterial.h>

#include <algorithm>
#include <cmath>
#include <cstring>

namespace caelestia::shell::components {

using Qt::StringLiterals::operator""_s;

namespace {

struct SparklineStrokeVertex {
    float x;
    float y;
    float ax;
    float ay;
    float bx;
    float by;
    float r;
    float g;
    float b;
    float a;
};

static_assert(sizeof(SparklineStrokeVertex) == 40);

const QSGGeometry::AttributeSet& strokeAttributes() {
    static const QSGGeometry::Attribute k_attrs[] = {
        QSGGeometry::Attribute::create(0, 2, QSGGeometry::FloatType, true),
        QSGGeometry::Attribute::create(1, 2, QSGGeometry::FloatType, false),
        QSGGeometry::Attribute::create(2, 2, QSGGeometry::FloatType, false),
        QSGGeometry::Attribute::create(3, 4, QSGGeometry::FloatType, false),
    };
    static const QSGGeometry::AttributeSet k_set = {
        .count = 4,
        .stride = sizeof(SparklineStrokeVertex),
        .attributes = k_attrs,
    };
    return k_set;
}

struct SparklineUniforms {
    float dpr;
    float halfWidth;
};

static_assert(sizeof(SparklineUniforms) == 8);

class SparklineStrokeMaterial : public QSGMaterial {
public:
    [[nodiscard]] QSGMaterialType* type() const override {
        static QSGMaterialType s_type;
        return &s_type;
    }

    [[nodiscard]] QSGMaterialShader* createShader(QSGRendererInterface::RenderMode mode) const override;

    int compare(const QSGMaterial* other) const override {
        const auto c =
            // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
            std::memcmp(&uniforms, &static_cast<const SparklineStrokeMaterial*>(other)->uniforms, sizeof(uniforms));
        return (c > 0) - (c < 0);
    }

    SparklineUniforms uniforms{};
};

class SparklineStrokeShader : public QSGMaterialShader {
public:
    SparklineStrokeShader() {
        setShaderFileName(VertexStage, u":/shaders/sparkline.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/shaders/sparkline.frag.qsb"_s);
    }

    bool updateUniformData(RenderState& state, QSGMaterial* newMaterial, QSGMaterial* oldMaterial) override {
        QByteArray* const buf = state.uniformData();
        Q_ASSERT(buf->size() >= 76);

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
        const auto& u = static_cast<SparklineStrokeMaterial*>(newMaterial)->uniforms;
        // NOLINTNEXTLINE(bugprone-suspicious-memory-comparison)
        if (!oldMaterial || std::memcmp(buf->constData() + 68, &u, sizeof(SparklineUniforms)) != 0) {
            std::memcpy(buf->data() + 68, &u, sizeof(SparklineUniforms));
            changed = true;
        }
        return changed;
    }
};

QSGMaterialShader* SparklineStrokeMaterial::createShader(QSGRendererInterface::RenderMode mode) const {
    Q_UNUSED(mode);
    return new SparklineStrokeShader;
}

} // namespace

SparklineItem::SparklineItem(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
    setClip(true);
}

void SparklineItem::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

QSGNode* SparklineItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) {
    Q_UNUSED(data);

    m_paintedSlideProgress = m_slideProgress;

    const bool has1 = m_line1 && m_line1->count() >= 2;
    const bool has2 = m_line2 && m_line2->count() >= 2;
    const qreal w = width();
    const qreal h = height();

    if ((!has1 && !has2) || m_historyLength < 2 || w <= 0.0 || h <= 0.0 || m_maxValue <= 0.0) {
        delete oldNode;
        return nullptr;
    }

    const int seg1 = has1 ? m_line1->count() - 1 : 0;
    const int seg2 = has2 ? m_line2->count() - 1 : 0;
    const int totalSegs = seg1 + seg2;

    const int fillVerts = totalSegs * 6;
    const int strokeVerts = totalSegs * 4;
    const int strokeIndices = totalSegs * 6;

    QSGNode* root = oldNode;
    QSGGeometryNode* fillNode = nullptr;
    QSGGeometryNode* strokeNode = nullptr;

    if (!root) {
        root = new QSGNode;

        fillNode = new QSGGeometryNode;
        auto* const fillGeom = new QSGGeometry(QSGGeometry::defaultAttributes_ColoredPoint2D(), fillVerts);
        fillGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        fillNode->setGeometry(fillGeom);
        fillNode->setFlag(QSGNode::OwnsGeometry);
        fillNode->setMaterial(new QSGVertexColorMaterial);
        fillNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(fillNode);

        strokeNode = new QSGGeometryNode;
        auto* const strokeGeom =
            new QSGGeometry(strokeAttributes(), strokeVerts, strokeIndices, QSGGeometry::UnsignedShortType);
        strokeGeom->setDrawingMode(QSGGeometry::DrawTriangles);
        strokeNode->setGeometry(strokeGeom);
        strokeNode->setFlag(QSGNode::OwnsGeometry);
        auto* const strokeMat = new SparklineStrokeMaterial;
        strokeMat->setFlag(QSGMaterial::Blending);
        strokeNode->setMaterial(strokeMat);
        strokeNode->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(strokeNode);
    } else {
        fillNode = static_cast<QSGGeometryNode*>(root->firstChild());
        strokeNode = static_cast<QSGGeometryNode*>(fillNode->nextSibling());

        if (fillNode->geometry()->vertexCount() != fillVerts)
            fillNode->geometry()->allocate(fillVerts);
        if (strokeNode->geometry()->vertexCount() != strokeVerts ||
            strokeNode->geometry()->indexCount() != strokeIndices)
            strokeNode->geometry()->allocate(strokeVerts, strokeIndices);
    }

    const auto dpr = window() ? static_cast<float>(window()->effectiveDevicePixelRatio()) : 1.0f;
    const auto halfW = static_cast<float>(m_lineWidth * 0.5);
    const float pad = halfW + 1.0f / std::max(dpr, 1.0f);
    const auto hf = static_cast<float>(h);
    const qreal stepX = w / static_cast<qreal>(m_historyLength - 1);

    auto* const fv = fillNode->geometry()->vertexDataAsColoredPoint2D();
    auto* const sv = static_cast<SparklineStrokeVertex*>(strokeNode->geometry()->vertexData());
    auto* const si = strokeNode->geometry()->indexDataAsUShort();

    int segIdx = 0;

    const auto emitSeries = [&](const CircularBuffer* buffer, const QColor& color, qreal fillAlpha) {
        const int len = buffer->count();
        const qreal startX = w - (len - 1) * stepX - stepX * m_slideProgress + stepX;

        const auto fa = static_cast<unsigned char>(std::round(std::clamp(fillAlpha, 0.0, 1.0) * 255.0));
        const auto fr = static_cast<unsigned char>(std::round(color.redF() * static_cast<float>(fa)));
        const auto fg = static_cast<unsigned char>(std::round(color.greenF() * static_cast<float>(fa)));
        const auto fb = static_cast<unsigned char>(std::round(color.blueF() * static_cast<float>(fa)));

        const float sa = color.alphaF();
        const float sr = color.redF() * sa;
        const float sg = color.greenF() * sa;
        const float sb = color.blueF() * sa;

        auto prevX = static_cast<float>(startX);
        auto prevY = static_cast<float>(h - (buffer->at(0) / m_maxValue) * h);

        for (int i = 1; i < len; ++i) {
            const auto curX = static_cast<float>(startX + i * stepX);
            const auto curY = static_cast<float>(h - (buffer->at(i) / m_maxValue) * h);

            // Fill trapezoid: (prevX, prevY)-(curX, curY)-(curX, h)-(prevX, h)
            const int fbBase = segIdx * 6;
            fv[fbBase + 0].set(prevX, prevY, fr, fg, fb, fa);
            fv[fbBase + 1].set(curX, curY, fr, fg, fb, fa);
            fv[fbBase + 2].set(prevX, hf, fr, fg, fb, fa);
            fv[fbBase + 3].set(curX, curY, fr, fg, fb, fa);
            fv[fbBase + 4].set(curX, hf, fr, fg, fb, fa);
            fv[fbBase + 5].set(prevX, hf, fr, fg, fb, fa);

            // Oriented capsule bounding quad for the stroke segment
            const float dx = curX - prevX;
            const float dy = curY - prevY;
            const float segLen = std::hypot(dx, dy);
            const float tx = segLen > 1e-5f ? (dx / segLen) * pad : pad;
            const float ty = segLen > 1e-5f ? (dy / segLen) * pad : 0.0f;
            const float nx = -ty;
            const float ny = tx;

            const auto vBase = static_cast<quint16>(segIdx * 4);
            const auto makeVert = [&](float vx, float vy) {
                return SparklineStrokeVertex{
                    .x = vx,
                    .y = vy,
                    .ax = prevX,
                    .ay = prevY,
                    .bx = curX,
                    .by = curY,
                    .r = sr,
                    .g = sg,
                    .b = sb,
                    .a = sa,
                };
            };
            sv[vBase + 0] = makeVert(prevX - tx + nx, prevY - ty + ny);
            sv[vBase + 1] = makeVert(curX + tx + nx, curY + ty + ny);
            sv[vBase + 2] = makeVert(prevX - tx - nx, prevY - ty - ny);
            sv[vBase + 3] = makeVert(curX + tx - nx, curY + ty - ny);

            const int iBase = segIdx * 6;
            si[iBase + 0] = vBase + 0;
            si[iBase + 1] = vBase + 1;
            si[iBase + 2] = vBase + 2;
            si[iBase + 3] = vBase + 2;
            si[iBase + 4] = vBase + 1;
            si[iBase + 5] = vBase + 3;

            prevX = curX;
            prevY = curY;
            ++segIdx;
        }
    };

    if (has1)
        emitSeries(m_line1, m_line1Color, m_line1FillAlpha);
    if (has2)
        emitSeries(m_line2, m_line2Color, m_line2FillAlpha);

    static_cast<SparklineStrokeMaterial*>(strokeNode->material())->uniforms = { .dpr = dpr, .halfWidth = halfW };
    fillNode->markDirty(QSGNode::DirtyGeometry);
    strokeNode->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    return root;
}

void SparklineItem::connectBuffer(CircularBuffer* buffer) {
    if (!buffer)
        return;

    connect(buffer, &CircularBuffer::valuesChanged, this, [this] {
        update();
    });
    connect(buffer, &QObject::destroyed, this, [this, buffer] {
        if (m_line1 == buffer) {
            m_line1 = nullptr;
            emit line1Changed();
        }
        if (m_line2 == buffer) {
            m_line2 = nullptr;
            emit line2Changed();
        }
        update();
    });
}

CircularBuffer* SparklineItem::line1() const {
    return m_line1;
}

void SparklineItem::setLine1(CircularBuffer* buffer) {
    if (m_line1 == buffer)
        return;
    if (m_line1)
        disconnect(m_line1, nullptr, this, nullptr);
    m_line1 = buffer;
    connectBuffer(buffer);
    emit line1Changed();
    update();
}

CircularBuffer* SparklineItem::line2() const {
    return m_line2;
}

void SparklineItem::setLine2(CircularBuffer* buffer) {
    if (m_line2 == buffer)
        return;
    if (m_line2)
        disconnect(m_line2, nullptr, this, nullptr);
    m_line2 = buffer;
    connectBuffer(buffer);
    emit line2Changed();
    update();
}

QColor SparklineItem::line1Color() const {
    return m_line1Color;
}

void SparklineItem::setLine1Color(const QColor& color) {
    if (m_line1Color == color)
        return;
    m_line1Color = color;
    emit line1ColorChanged();
    update();
}

QColor SparklineItem::line2Color() const {
    return m_line2Color;
}

void SparklineItem::setLine2Color(const QColor& color) {
    if (m_line2Color == color)
        return;
    m_line2Color = color;
    emit line2ColorChanged();
    update();
}

qreal SparklineItem::line1FillAlpha() const {
    return m_line1FillAlpha;
}

void SparklineItem::setLine1FillAlpha(qreal alpha) {
    if (qFuzzyCompare(m_line1FillAlpha, alpha))
        return;
    m_line1FillAlpha = alpha;
    emit line1FillAlphaChanged();
    update();
}

qreal SparklineItem::line2FillAlpha() const {
    return m_line2FillAlpha;
}

void SparklineItem::setLine2FillAlpha(qreal alpha) {
    if (qFuzzyCompare(m_line2FillAlpha, alpha))
        return;
    m_line2FillAlpha = alpha;
    emit line2FillAlphaChanged();
    update();
}

qreal SparklineItem::maxValue() const {
    return m_maxValue;
}

void SparklineItem::setMaxValue(qreal value) {
    if (qFuzzyCompare(m_maxValue, value))
        return;
    m_maxValue = value;
    emit maxValueChanged();
    update();
}

qreal SparklineItem::slideProgress() const {
    return m_slideProgress;
}

void SparklineItem::setSlideProgress(qreal progress) {
    if (qFuzzyCompare(m_slideProgress, progress))
        return;
    m_slideProgress = progress;
    emit slideProgressChanged();

    // Sliding only shifts the graph sideways, so repaint once it has moved half a device pixel
    const qreal stepX = width() / qMax(m_historyLength - 1, 1);
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    if (qAbs(progress - m_paintedSlideProgress) * stepX * dpr >= 0.5)
        update();
}

int SparklineItem::historyLength() const {
    return m_historyLength;
}

void SparklineItem::setHistoryLength(int length) {
    if (m_historyLength == length)
        return;
    m_historyLength = length;
    emit historyLengthChanged();
    update();
}

qreal SparklineItem::lineWidth() const {
    return m_lineWidth;
}

void SparklineItem::setLineWidth(qreal width) {
    if (qFuzzyCompare(m_lineWidth, width))
        return;
    m_lineWidth = width;
    emit lineWidthChanged();
    update();
}

} // namespace caelestia::shell::components
