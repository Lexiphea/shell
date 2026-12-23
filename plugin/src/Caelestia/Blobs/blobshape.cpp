#include "blobshape.hpp"

#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgnode.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "blobgroup.hpp"
#include "blobinvertedrect.hpp"

namespace caelestia::shell::blobs {

namespace {

float deformPadding(const QMatrix4x4& dm, float hw, float hh) {
    // Bounding box of the deformed shape: |M * corners|
    const float dm00 = dm(0, 0);
    const float dm01 = dm(0, 1);
    const float dm10 = dm(1, 0);
    const float dm11 = dm(1, 1);
    const float boundX = std::abs(dm00) * hw + std::abs(dm01) * hh;
    const float boundY = std::abs(dm10) * hw + std::abs(dm11) * hh;
    return std::max({ boundX - hw, boundY - hh, 0.0f });
}

float cpuSdBox(float px, float py, float cx, float cy, float hw, float hh) {
    const float dx = std::abs(px - cx) - hw;
    const float dy = std::abs(py - cy) - hh;
    const float mdx = std::max(dx, 0.0f);
    const float mdy = std::max(dy, 0.0f);
    return std::sqrt(mdx * mdx + mdy * mdy) + std::min(std::max(dx, dy), 0.0f);
}

float cpuSmoothstep(float edge0, float edge1, float x) {
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float cornerFillFactor(float sd, float smoothFactor) {
    // Continuous two-sided window. The corner is squared (factor -> 0) only within
    // ±smoothFactor of the neighbour's edge (the visible junction); it keeps its full
    // radius both far outside the neighbour and deep inside it (where it is buried and
    // squaring would only crease the interior). C0-continuous across sd = 0, so the radius
    // doesn't snap full<->square on sub-pixel motion as a corner crosses the edge.
    const float outside = cpuSmoothstep(0.0f, smoothFactor, sd); // 0 at edge, ->1 far outside
    const float inside = cpuSmoothstep(0.0f, -smoothFactor, sd); // 0 at edge, ->1 deep inside
    return std::max(outside, inside);
}

// Corner order matches BlobRectData::radius: TR, BR, BL, TL
void rectCorners(const BlobRectData& r, float outX[4], float outY[4]) {
    outX[0] = r.cx + r.hw;
    outY[0] = r.cy - r.hh;
    outX[1] = r.cx + r.hw;
    outY[1] = r.cy + r.hh;
    outX[2] = r.cx - r.hw;
    outY[2] = r.cy + r.hh;
    outX[3] = r.cx - r.hw;
    outY[3] = r.cy - r.hh;
}

} // namespace

BlobShape::BlobShape(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
}

BlobGroup* BlobShape::group() const {
    return m_group;
}

void BlobShape::setGroup(BlobGroup* g) {
    if (m_group == g)
        return;
    if (m_group && isComponentComplete())
        unregisterFromGroup();
    m_group = g;
    if (m_group && isComponentComplete())
        registerWithGroup();
    emit groupChanged();
    markGroupDirty();
}

qreal BlobShape::radius() const {
    return m_radius;
}

void BlobShape::setRadius(qreal r) {
    if (qFuzzyCompare(m_radius, r))
        return;
    m_radius = r;
    emit radiusChanged();
    markGroupDirty();
}

QMatrix4x4 BlobShape::deformMatrix() const {
    return m_centeredDeformMatrix;
}

QMatrix4x4 BlobShape::rawDeformMatrix() const {
    return m_deformMatrix;
}

void BlobShape::componentComplete() {
    QQuickItem::componentComplete();
    if (m_group)
        registerWithGroup();
}

void BlobShape::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    updateCenteredDeformMatrix();
    if (m_group) {
        // Accumulate sub-pixel drift so slow movements don't desync the shader
        m_pendingDx += static_cast<float>(newGeometry.x() - oldGeometry.x());
        m_pendingDy += static_cast<float>(newGeometry.y() - oldGeometry.y());
        const auto dw = std::abs(newGeometry.width() - oldGeometry.width());
        const auto dh = std::abs(newGeometry.height() - oldGeometry.height());
        if (std::abs(m_pendingDx) > 0.5f || std::abs(m_pendingDy) > 0.5f || dw > 0.5 || dh > 0.5) {
            m_pendingDx = 0;
            m_pendingDy = 0;
            m_group->markShapeDirty(this);
        }
    }
}

void BlobShape::markGroupDirty() const {
    if (m_group)
        m_group->markDirty();
}

void BlobShape::updateCenteredDeformMatrix() {
    const auto cx = static_cast<float>(width()) * 0.5f;
    const auto cy = static_cast<float>(height()) * 0.5f;
    QMatrix4x4 result;
    result.translate(cx, cy);
    result *= m_deformMatrix;
    result.translate(-cx, -cy);
    if (m_centeredDeformMatrix != result) {
        m_centeredDeformMatrix = result;
        emit deformMatrixChanged();
    }
}

bool BlobShape::isInvertedRect() const {
    return false;
}

bool BlobShape::isExcluded(const BlobShape* other) const {
    Q_UNUSED(other);
    return false;
}

void BlobShape::cornerRadii(float out[4]) const {
    const auto maxR = static_cast<float>(std::min(width(), height())) * 0.5f;
    const auto r = std::min(static_cast<float>(m_radius), maxR);
    out[0] = r;
    out[1] = r;
    out[2] = r;
    out[3] = r;
}

void BlobShape::updatePhysics() {}

void BlobShape::registerWithGroup() {
    if (m_group)
        m_group->addShape(this);
}

void BlobShape::unregisterFromGroup() {
    if (m_group)
        m_group->removeShape(this);
}

void BlobShape::updatePolish() {
    if (!m_group)
        return;

    // Ensure all shapes have up-to-date physics (only once per frame)
    m_group->ensurePhysicsUpdated();

    const auto pad = static_cast<float>(m_group->smoothing());

    updatePaddedBounds(pad);

    // Tracks shape pointers parallel to m_cachedRects for pairwise exclusion lookups
    RectShapes rectShapes;
    collectNearbyRects(pad, rectShapes);
    computeExcludeMasks(rectShapes);
    cacheInvertedRect(pad);
    precomputeBorderData(pad);
    applyCornerFill(pad);
}

QRectF BlobShape::localPaddedRect(float pad) const {
    if (isInvertedRect())
        return { 0, 0, width(), height() };

    const auto hw = static_cast<float>(width()) * 0.5f;
    const auto hh = static_cast<float>(height()) * 0.5f;
    const auto totalPad = static_cast<double>(pad + deformPadding(m_deformMatrix, hw, hh));

    return { -totalPad, -totalPad, width() + 2.0 * totalPad, height() + 2.0 * totalPad };
}

QRectF BlobShape::paddedSceneRect(const QPointF& scenePos, float pad) const {
    return localPaddedRect(pad).translated(scenePos);
}

void BlobShape::updatePaddedBounds(float pad) {
    m_localPaddedRect = localPaddedRect(pad);
    m_paddedSceneRect = m_localPaddedRect.translated(mapToScene(QPointF(0, 0)));
}

void BlobShape::writeRectData(BlobRectData& r, const QPointF& scenePos) const {
    const QMatrix4x4& dm = m_deformMatrix;
    const float m00 = dm(0, 0);
    const float m10 = dm(1, 0);
    const float m01 = dm(0, 1);
    const float m11 = dm(1, 1);

    r.cx = static_cast<float>(scenePos.x() + width() / 2.0);
    r.cy = static_cast<float>(scenePos.y() + height() / 2.0);
    r.hw = static_cast<float>(width() / 2.0);
    r.hh = static_cast<float>(height() / 2.0);
    cornerRadii(r.radius);

    // Pre-compute inverse deformation matrix
    const float det = m00 * m11 - m01 * m10;
    const float invDet = std::abs(det) > 1e-6f ? 1.0f / det : 1.0f;
    r.invDeform[0] = m11 * invDet;
    r.invDeform[1] = -m10 * invDet;
    r.invDeform[2] = -m01 * invDet;
    r.invDeform[3] = m00 * invDet;

    // Pre-compute minimum eigenvalue (avoids per-pixel sqrt)
    const float halfTr = 0.5f * (m00 + m11);
    const float halfDiff = 0.5f * (m00 - m11);
    r.minEig = halfTr - std::sqrt(halfDiff * halfDiff + m01 * m01);

    // Pre-compute screen-space AABB half-extents
    r.screenHalfX = std::abs(m00) * r.hw + std::abs(m01) * r.hh;
    r.screenHalfY = std::abs(m10) * r.hw + std::abs(m11) * r.hh;
}

void BlobShape::collectNearbyRects(float pad, RectShapes& rectShapes) {
    m_cachedRects.clear();
    m_cachedMyIndex = -2;

    const bool inverted = isInvertedRect();

    m_cachedRects.reserve(k_maxRects);

    for (BlobShape* other : m_group->shapes()) {
        if (m_cachedRects.size() >= k_maxRects)
            break;

        if (other->isInvertedRect())
            continue;

        // Skip zero-size rects
        if (other->width() <= 0 || other->height() <= 0)
            continue;

        if (isExcluded(other))
            continue;

        const QPointF otherScene = other->mapToScene(QPointF(0, 0));

        // An inverted rect smins against every shape, others only against overlapping ones
        if (!inverted && !m_paddedSceneRect.intersects(other->paddedSceneRect(otherScene, pad)))
            continue;

        if (other == this)
            m_cachedMyIndex = static_cast<int>(m_cachedRects.size());

        BlobRectData r;
        other->writeRectData(r, otherScene);
        m_cachedRects.append(r);
        rectShapes.append(other);
    }

    if (inverted)
        m_cachedMyIndex = -1;
}

void BlobShape::computeExcludeMasks(const RectShapes& rectShapes) {
    // collectNearbyRects starts with empty masks. Each pair sets both bits.
    const auto cachedCount = m_cachedRects.size();
    for (qsizetype i = 0; i < cachedCount; ++i) {
        const BlobShape* si = rectShapes[i];
        for (qsizetype j = i + 1; j < cachedCount; ++j) {
            const BlobShape* sj = rectShapes[j];
            if (si->isExcluded(sj) || sj->isExcluded(si)) {
                m_cachedRects[i].excludeMask |= 1u << static_cast<quint32>(j);
                m_cachedRects[j].excludeMask |= 1u << static_cast<quint32>(i);
            }
        }
    }
}

bool BlobShape::isNearInvertedBorder(const QRectF& inner, qreal margin) const {
    // Near border if any edge of padded rect is within margin of inner edge
    const QRectF& r = m_paddedSceneRect;
    return r.left() < inner.left() + margin || r.right() > inner.right() - margin || r.top() < inner.top() + margin ||
           r.bottom() > inner.bottom() - margin;
}

void BlobShape::cacheInvertedRect(float pad) {
    m_cachedHasInverted = false;
    m_cachedHasAnySink = false;
    m_cachedInvertedRadius = 0;
    m_cachedKFrame = 1.0f;
    memset(m_cachedInvertedOuter, 0, sizeof(m_cachedInvertedOuter));
    memset(m_cachedInvertedInner, 0, sizeof(m_cachedInvertedInner));

    const auto* inv = m_group->invertedRect();
    if (!inv)
        return;

    const QRectF outer(inv->mapToScene(QPointF(0, 0)), inv->size());
    const QRectF inner = outer.adjusted(inv->borderLeft(), inv->borderTop(), -inv->borderRight(), -inv->borderBottom());

    // Only rects near the border (within 2x smoothing of the inner edge) need it
    if (!isInvertedRect() && !isNearInvertedBorder(inner, static_cast<qreal>(pad) * 2.0))
        return;

    m_cachedHasInverted = true;
    m_cachedInvertedRadius = static_cast<float>(inv->radius());

    // Shader takes boxes as centre + half size
    const auto toCentreHalf = [](const QRectF& r, float out[4]) {
        out[0] = static_cast<float>(r.center().x());
        out[1] = static_cast<float>(r.center().y());
        out[2] = static_cast<float>(r.width() / 2.0);
        out[3] = static_cast<float>(r.height() / 2.0);
    };
    toCentreHalf(outer, m_cachedInvertedOuter);
    toCentreHalf(inner, m_cachedInvertedInner);
}

void BlobShape::precomputeBorderData(float smoothFactor) {
    m_cachedHasAnySink = false;
    m_cachedKFrame = 1.0f;
    if (!m_cachedHasInverted)
        return;

    const float innerTop = m_cachedInvertedInner[1] - m_cachedInvertedInner[3];
    const float innerBot = m_cachedInvertedInner[1] + m_cachedInvertedInner[3];
    const float innerLeft = m_cachedInvertedInner[0] - m_cachedInvertedInner[2];
    const float innerRight = m_cachedInvertedInner[0] + m_cachedInvertedInner[2];
    const float outerTop = m_cachedInvertedOuter[1] - m_cachedInvertedOuter[3];
    const float outerBot = m_cachedInvertedOuter[1] + m_cachedInvertedOuter[3];
    const float outerLeft = m_cachedInvertedOuter[0] - m_cachedInvertedOuter[2];
    const float outerRight = m_cachedInvertedOuter[0] + m_cachedInvertedOuter[2];
    const float minThick =
        std::min({ innerTop - outerTop, outerBot - innerBot, innerLeft - outerLeft, outerRight - innerRight });
    m_cachedKFrame = std::clamp(std::min(smoothFactor, minThick - 1.0f), 1.0f, smoothFactor);
    constexpr float k_sqrt2 = std::numbers::sqrt2_v<float>;
    const float preOff = smoothFactor * (2.0f - k_sqrt2) * 0.5f;

    for (auto& r : m_cachedRects) {
        const float distY0 = (r.cy + r.screenHalfY) - innerTop;
        const float distY1 = innerBot - (r.cy - r.screenHalfY);
        const float distX0 = (r.cx + r.screenHalfX) - innerLeft;
        const float distX1 = innerRight - (r.cx - r.screenHalfX);

        r.yProx = 1.0f - std::min(cpuSmoothstep(0.0f, smoothFactor, distY0), cpuSmoothstep(0.0f, smoothFactor, distY1));
        r.xProx = 1.0f - std::min(cpuSmoothstep(0.0f, smoothFactor, distX0), cpuSmoothstep(0.0f, smoothFactor, distX1));

        const float topPen = std::clamp(innerTop - (r.cy + r.screenHalfY) - preOff, 0.0f, innerTop - outerTop);
        const float botPen = std::clamp((r.cy - r.screenHalfY) - innerBot - preOff, 0.0f, outerBot - innerBot);
        const float leftPen = std::clamp(innerLeft - (r.cx + r.screenHalfX) - preOff, 0.0f, innerLeft - outerLeft);
        const float rightPen = std::clamp((r.cx - r.screenHalfX) - innerRight - preOff, 0.0f, outerRight - innerRight);

        if (std::max({ topPen, botPen, leftPen, rightPen }) > 0.0f) {
            r.hasSink = 1.0f;
            m_cachedHasAnySink = true;
        } else {
            r.hasSink = 0.0f;
        }
    }
}

void BlobShape::accumulateNeighbourFill(
    qsizetype index, const float cornerX[4], const float cornerY[4], float smoothFactor, float factors[4]) const {
    const auto rectCount = m_cachedRects.size();
    const quint32 excludeMask = m_cachedRects[index].excludeMask;

    for (qsizetype j = 0; j < rectCount; ++j) {
        if (j == index)
            continue;
        if (excludeMask & (1u << static_cast<quint32>(j)))
            continue;

        const auto& rj = m_cachedRects[j];
        // The frame sees every panel. Skip all four distances if neither
        // edge on one axis can put a corner within the smoothing range.
        const float dx = std::min(std::abs(cornerX[0] - rj.cx), std::abs(cornerX[2] - rj.cx)) - rj.hw;
        const float dy = std::min(std::abs(cornerY[0] - rj.cy), std::abs(cornerY[2] - rj.cy)) - rj.hh;
        if (dx >= smoothFactor || dy >= smoothFactor)
            continue;

        // Only square corners near the edge. Buried corners retain their radius.
        for (int k = 0; k < 4; ++k) {
            const float sd = cpuSdBox(cornerX[k], cornerY[k], rj.cx, rj.cy, rj.hw, rj.hh);
            factors[k] = std::min(factors[k], cornerFillFactor(sd, smoothFactor));
        }
    }
}

void BlobShape::accumulateInvertedFill(
    const float cornerX[4], const float cornerY[4], float smoothFactor, float factors[4]) const {
    const float icx = m_cachedInvertedInner[0];
    const float icy = m_cachedInvertedInner[1];
    const float ihw = m_cachedInvertedInner[2];
    const float ihh = m_cachedInvertedInner[3];

    for (int k = 0; k < 4; ++k) {
        const float sd = cpuSdBox(cornerX[k], cornerY[k], icx, icy, ihw, ihh);
        factors[k] = std::min(factors[k], cpuSmoothstep(0.0f, smoothFactor, -sd));
    }
}

void BlobShape::applyCornerFill(float smoothFactor) {
    // Pre-computes effective per-corner radii (moves O(N^2) work from GPU to CPU)
    constexpr float k_minR = 2.0f;
    const bool cornerFill = m_group->cornerFill();
    const auto rectCount = m_cachedRects.size();

    for (qsizetype i = 0; i < rectCount; ++i) {
        float cornerX[4];
        float cornerY[4];
        rectCorners(m_cachedRects[i], cornerX, cornerY);

        float factors[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
        if (cornerFill) {
            accumulateNeighbourFill(i, cornerX, cornerY, smoothFactor, factors);
            if (m_cachedHasInverted)
                accumulateInvertedFill(cornerX, cornerY, smoothFactor, factors);
        }

        // Combine base radii with fill factors into effective per-corner radii
        auto& ri = m_cachedRects[i];
        for (int k = 0; k < 4; ++k) {
            ri.radius[k] = std::max(ri.radius[k] * factors[k], k_minR);
        }
    }
}

QSGNode* BlobShape::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) {
    Q_UNUSED(data);

    if (!m_group || (!isInvertedRect() && m_cachedMyIndex < 0)) {
        delete oldNode;
        return nullptr;
    }

    auto* node = static_cast<QSGGeometryNode*>(oldNode);
    if (!node) {
        node = new QSGGeometryNode;

        auto* geometry = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);

        auto* material = new BlobMaterial;
        material->setFlag(QSGMaterial::Blending);
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    // Update geometry
    auto* geometry = node->geometry();
    auto* v = geometry->vertexDataAsTexturedPoint2D();

    const auto x0 = static_cast<float>(m_localPaddedRect.x());
    const auto y0 = static_cast<float>(m_localPaddedRect.y());
    const float x1 = x0 + static_cast<float>(m_localPaddedRect.width());
    const float y1 = y0 + static_cast<float>(m_localPaddedRect.height());

    // Trim only the draw quad. Neighbour searches and shader coordinates
    // still use the original bounds. Keep a pixel for rounding at the edge.
    float dx = 0;
    float dy = 0;
    if (m_cachedMyIndex >= 0 && m_cachedHasInverted) {
        const auto& r = m_cachedRects.at(m_cachedMyIndex);
        if ((r.xProx > 0 || r.yProx > 0) && r.undeformed() &&
            (!window() || window()->effectiveDevicePixelRatio() >= 1)) {
            const auto pad = static_cast<float>(m_group->smoothing());
            dx = std::max(0.0f, pad - BlobRectData::blendReach(pad, r.xProx) - 1.0f);
            dy = std::max(0.0f, pad - BlobRectData::blendReach(pad, r.yProx) - 1.0f);
        }
    }
    const float u = dx > 0 ? dx / (x1 - x0) : 0;
    const float t = dy > 0 ? dy / (y1 - y0) : 0;
    // Reuse only an exact match. Translation still changes the shader coordinates.
    const std::array quad{ x0 + dx, y0 + dy, x1 - dx, y1 - dy, u, t };
    if (oldNode && quad == std::array{ v[0].x, v[0].y, v[3].x, v[3].y, v[0].tx, v[0].ty }) {
        updateMaterial(node);
        return node;
    }
    v[0].set(x0 + dx, y0 + dy, u, t);
    v[1].set(x1 - dx, y0 + dy, 1 - u, t);
    v[2].set(x0 + dx, y1 - dy, u, 1 - t);
    v[3].set(x1 - dx, y1 - dy, 1 - u, 1 - t);

    node->markDirty(QSGNode::DirtyGeometry);

    updateMaterial(node);

    return node;
}

void BlobShape::updateMaterial(QSGGeometryNode* node) const {
    auto* material = static_cast<BlobMaterial*>(node->material());
    material->m_paddedX = static_cast<float>(m_paddedSceneRect.x());
    material->m_paddedY = static_cast<float>(m_paddedSceneRect.y());
    material->m_paddedW = static_cast<float>(m_paddedSceneRect.width());
    material->m_paddedH = static_cast<float>(m_paddedSceneRect.height());
    material->m_smoothFactor = static_cast<float>(m_group->smoothing());
    material->m_myIndex = m_cachedMyIndex;
    material->m_color = m_group->color();
    material->m_replaceUnderneath = m_group->replaceUnderneath();
    material->m_hasInverted = 0;
    if (m_cachedHasInverted)
        material->m_hasInverted = m_cachedHasAnySink ? 2 : 1;
    material->m_invertedRadius = m_cachedInvertedRadius;
    material->m_kFrame = m_cachedKFrame;
    memcpy(material->m_invertedOuter, m_cachedInvertedOuter, sizeof(m_cachedInvertedOuter));
    memcpy(material->m_invertedInner, m_cachedInvertedInner, sizeof(m_cachedInvertedInner));

    const int count = static_cast<int>(m_cachedRects.size());
    material->m_rectCount = count;
    for (int i = 0; i < count; ++i)
        material->m_rects[i] = m_cachedRects[i];

    node->markDirty(QSGNode::DirtyMaterial);
}

} // namespace caelestia::shell::blobs
