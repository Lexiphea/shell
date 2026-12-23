#include "blobinvertedrect.hpp"

#include <qquickwindow.h>
#include <qsggeometry.h>
#include <qsgnode.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "blobgroup.hpp"
#include "blobmaterial.hpp"

namespace caelestia::shell::blobs {

BlobInvertedRect::BlobInvertedRect(QQuickItem* parent)
    : BlobShape(parent) {}

namespace {

void setFrameIndices(quint16* idx) {
    // Top strip: 0-1-4, 1-5-4
    idx[0] = 0;
    idx[1] = 1;
    idx[2] = 4;
    idx[3] = 1;
    idx[4] = 5;
    idx[5] = 4;
    // Right strip: 1-2-5, 2-6-5
    idx[6] = 1;
    idx[7] = 2;
    idx[8] = 5;
    idx[9] = 2;
    idx[10] = 6;
    idx[11] = 5;
    // Bottom strip: 2-3-6, 3-7-6
    idx[12] = 2;
    idx[13] = 3;
    idx[14] = 6;
    idx[15] = 3;
    idx[16] = 7;
    idx[17] = 6;
    // Left strip: 3-0-7, 0-4-7
    idx[18] = 3;
    idx[19] = 0;
    idx[20] = 7;
    idx[21] = 0;
    idx[22] = 4;
    idx[23] = 7;
}

} // namespace

float BlobInvertedRect::frameInset(float pad) const {
    // The frame can only blend with a panel within the smoothing distance.
    constexpr float k_fringe = 2.0f;
    const float full = std::min(pad * 2.0f, pad + std::max(0.0f, m_cachedInvertedRadius) + k_fringe);
    if (m_cachedHasAnySink || m_cachedInvertedRadius > 0 || (window() && window()->effectiveDevicePixelRatio() < 1))
        return full;

    // Panels outside the inner edge have full proximity on the facing axis.
    const float reach = BlobRectData::blendReach(pad, 1.0f);
    float inset = k_fringe;
    for (const auto& r : m_cachedRects) {
        if (!r.undeformed())
            return full;
        const float gapX = std::abs(r.cx - m_cachedInvertedInner[0]) - m_cachedInvertedInner[2] - r.hw;
        const float gapY = std::abs(r.cy - m_cachedInvertedInner[1]) - m_cachedInvertedInner[3] - r.hh;
        const float gap = std::max(gapX, gapY);
        if (gap < 0)
            return full;
        inset = std::max(inset, k_fringe + reach - gap);
    }
    return std::min(inset, full);
}

QSGNode* BlobInvertedRect::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) {
    Q_UNUSED(data);

    if (!m_group) {
        delete oldNode;
        return nullptr;
    }

    const float inset = frameInset(static_cast<float>(m_group->smoothing()));
    const float holeLeft = static_cast<float>(m_borderLeft) + inset;
    const float holeTop = static_cast<float>(m_borderTop) + inset;
    const float holeRight = static_cast<float>(width() - m_borderRight) - inset;
    const float holeBot = static_cast<float>(height() - m_borderBottom) - inset;

    // If the hole is too small or invalid, fall back to full quad
    auto* node = static_cast<QSGGeometryNode*>(oldNode);

    if (holeLeft >= holeRight || holeTop >= holeBot) {
        // The base class reuses the node as a plain quad, so it can't be given the indexed frame
        if (node && node->geometry()->vertexCount() != 4) {
            delete node;
            node = nullptr;
        }
        return BlobShape::updatePaintNode(node, nullptr);
    }

    const bool needsRebuild = !node || node->geometry()->vertexCount() != 8;

    if (needsRebuild) {
        delete oldNode;
        node = new QSGGeometryNode;

        auto* geometry =
            new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 8, 24, QSGGeometry::UnsignedShortType);
        geometry->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);

        setFrameIndices(geometry->indexDataAsUShort());

        auto* material = new BlobMaterial;
        material->setFlag(QSGMaterial::Blending);
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    // Outer bounds (local coords)
    const auto x0 = static_cast<float>(m_localPaddedRect.x());
    const auto y0 = static_cast<float>(m_localPaddedRect.y());
    const float x1 = x0 + static_cast<float>(m_localPaddedRect.width());
    const float y1 = y0 + static_cast<float>(m_localPaddedRect.height());
    const float w = x1 - x0;
    const float h = y1 - y0;

    // Update vertex positions and texture coordinates
    auto* v = node->geometry()->vertexDataAsTexturedPoint2D();

    // Local origin is always (0, 0). The outer size and hole determine all eight vertices.
    const std::array bounds{ x1, y1, holeLeft, holeTop, holeRight, holeBot };
    if (!needsRebuild && bounds == std::array{ v[2].x, v[2].y, v[4].x, v[4].y, v[6].x, v[6].y }) {
        updateMaterial(node);
        return node;
    }
    // Outer corners
    v[0].set(x0, y0, 0.0f, 0.0f);
    v[1].set(x1, y0, 1.0f, 0.0f);
    v[2].set(x1, y1, 1.0f, 1.0f);
    v[3].set(x0, y1, 0.0f, 1.0f);
    // Inner corners (hole)
    v[4].set(holeLeft, holeTop, (holeLeft - x0) / w, (holeTop - y0) / h);
    v[5].set(holeRight, holeTop, (holeRight - x0) / w, (holeTop - y0) / h);
    v[6].set(holeRight, holeBot, (holeRight - x0) / w, (holeBot - y0) / h);
    v[7].set(holeLeft, holeBot, (holeLeft - x0) / w, (holeBot - y0) / h);

    node->markDirty(QSGNode::DirtyGeometry);

    updateMaterial(node);

    return node;
}

BlobInvertedRect::~BlobInvertedRect() {
    if (m_group)
        m_group->clearInvertedRect(this);
}

qreal BlobInvertedRect::borderLeft() const {
    return m_borderLeft;
}

void BlobInvertedRect::setBorderLeft(qreal v) {
    if (qFuzzyCompare(m_borderLeft, v))
        return;
    m_borderLeft = v;
    emit borderLeftChanged();
    markGroupDirty();
}

qreal BlobInvertedRect::borderRight() const {
    return m_borderRight;
}

void BlobInvertedRect::setBorderRight(qreal v) {
    if (qFuzzyCompare(m_borderRight, v))
        return;
    m_borderRight = v;
    emit borderRightChanged();
    markGroupDirty();
}

qreal BlobInvertedRect::borderTop() const {
    return m_borderTop;
}

void BlobInvertedRect::setBorderTop(qreal v) {
    if (qFuzzyCompare(m_borderTop, v))
        return;
    m_borderTop = v;
    emit borderTopChanged();
    markGroupDirty();
}

qreal BlobInvertedRect::borderBottom() const {
    return m_borderBottom;
}

void BlobInvertedRect::setBorderBottom(qreal v) {
    if (qFuzzyCompare(m_borderBottom, v))
        return;
    m_borderBottom = v;
    emit borderBottomChanged();
    markGroupDirty();
}

bool BlobInvertedRect::isInvertedRect() const {
    return true;
}

void BlobInvertedRect::registerWithGroup() {
    if (m_group)
        m_group->setInvertedRect(this);
}

void BlobInvertedRect::unregisterFromGroup() {
    if (m_group)
        m_group->clearInvertedRect(this);
}

} // namespace caelestia::shell::blobs
