#include "blobrect.hpp"

#include <algorithm>
#include <cmath>

#include "blobgroup.hpp"

namespace caelestia::shell::blobs {

BlobRect::BlobRect(QQuickItem* parent)
    : BlobShape(parent) {}

BlobRect::~BlobRect() {
    if (m_group)
        m_group->removeShape(this);
}

void BlobRect::updatePolish() {
    BlobShape::updatePolish();

    if (m_physicsActive) {
        // Check if deformation is visually imperceptible
        const float totalDelta = std::abs(m_dm00 - 1.0f) + std::abs(m_dm01) + std::abs(m_dm11 - 1.0f);
        const float totalVel = std::abs(m_dmVel00) + std::abs(m_dmVel01) + std::abs(m_dmVel11);

        if (totalDelta < 0.004f && totalVel < 0.05f) {
            // Snap to rest, no visible deformation
            resetDeform();
        } else {
            QMetaObject::invokeMethod(
                this,
                [this] {
                    if (m_physicsActive && m_group)
                        m_group->markShapeDirty(this);
                },
                Qt::QueuedConnection);
        }
    }
}

void BlobRect::updatePhysics() {
    const QPointF scenePos = mapToScene(QPointF(width() / 2.0, height() / 2.0));

    if (!m_hasPrevPos) {
        m_prevScenePos = scenePos;
        m_elapsed.start();
        m_hasPrevPos = true;
        return;
    }

    const float dt = static_cast<float>(m_elapsed.restart()) / 1000.0f;
    if (dt > 0.1f || dt < 0.001f) {
        m_prevScenePos = scenePos;
        // Still check atRest on skipped frames to avoid getting stuck
        if (m_physicsActive)
            checkAtRest(0.0f);
        return;
    }

    const float velX = static_cast<float>(scenePos.x() - m_prevScenePos.x()) / dt;
    const float velY = static_cast<float>(scenePos.y() - m_prevScenePos.y()) / dt;
    m_prevScenePos = scenePos;

    const float speed = std::sqrt(velX * velX + velY * velY);

    if (!m_physicsActive) {
        if (speed < 5.0f)
            return;
        m_physicsActive = true;
    }

    // Compute target deformation matrix from velocity
    // R(θ) * diag(stretch, compress) * R(θ)^T
    const auto stretchFactor = static_cast<float>(m_deformScale);
    constexpr float k_maxStretch = 0.35f;

    float target00 = 1.0f;
    float target01 = 0.0f;
    float target11 = 1.0f;

    if (speed > 5.0f) {
        const float targetStretch = 1.0f + std::min(speed * stretchFactor, k_maxStretch);
        const float targetCompress = 1.0f / targetStretch;

        const float cosA = velX / speed;
        const float sinA = velY / speed;
        const float cos2 = cosA * cosA;
        const float sin2 = sinA * sinA;
        const float cs = cosA * sinA;

        target00 = targetStretch * cos2 + targetCompress * sin2;
        target01 = (targetStretch - targetCompress) * cs;
        target11 = targetStretch * sin2 + targetCompress * cos2;
    }

    // Underdamped spring on each matrix component. Damping is integrated implicitly
    // (the friction term uses the new velocity, solved in closed form) so the 1/(1 + c*dt)
    // factor stays in (0, 1) for any dt; an explicit -c*v*dt term would flip sign and inject
    // energy once c*dt > 1 (here dt > ~62ms), making the deformation diverge on slow frames.
    constexpr float k_stiffness = 200.0f;
    constexpr float k_damping = 16.0f;
    const float invDamp = 1.0f / (1.0f + k_damping * dt);

    m_dmVel00 = (m_dmVel00 - k_stiffness * (m_dm00 - target00) * dt) * invDamp;
    m_dm00 += m_dmVel00 * dt;

    m_dmVel01 = (m_dmVel01 - k_stiffness * (m_dm01 - target01) * dt) * invDamp;
    m_dm01 += m_dmVel01 * dt;

    m_dmVel11 = (m_dmVel11 - k_stiffness * (m_dm11 - target11) * dt) * invDamp;
    m_dm11 += m_dmVel11 * dt;

    m_deformMatrix = QMatrix4x4(m_dm00, m_dm01, 0, 0, m_dm01, m_dm11, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1);
    emit rawDeformMatrixChanged();
    updateCenteredDeformMatrix();

    checkAtRest(speed);
}

qreal BlobRect::deformScale() const {
    return m_deformScale;
}

void BlobRect::setDeformScale(qreal s) {
    if (!qFuzzyCompare(m_deformScale, s)) {
        m_deformScale = s;
        emit deformScaleChanged();
    }
}

qreal BlobRect::topLeftRadius() const {
    return m_topLeftRadius;
}

void BlobRect::setTopLeftRadius(qreal r) {
    if (!qFuzzyCompare(m_topLeftRadius, r)) {
        m_topLeftRadius = r;
        emit topLeftRadiusChanged();
        markGroupDirty();
    }
}

qreal BlobRect::topRightRadius() const {
    return m_topRightRadius;
}

void BlobRect::setTopRightRadius(qreal r) {
    if (!qFuzzyCompare(m_topRightRadius, r)) {
        m_topRightRadius = r;
        emit topRightRadiusChanged();
        markGroupDirty();
    }
}

qreal BlobRect::bottomLeftRadius() const {
    return m_bottomLeftRadius;
}

void BlobRect::setBottomLeftRadius(qreal r) {
    if (!qFuzzyCompare(m_bottomLeftRadius, r)) {
        m_bottomLeftRadius = r;
        emit bottomLeftRadiusChanged();
        markGroupDirty();
    }
}

qreal BlobRect::bottomRightRadius() const {
    return m_bottomRightRadius;
}

void BlobRect::setBottomRightRadius(qreal r) {
    if (!qFuzzyCompare(m_bottomRightRadius, r)) {
        m_bottomRightRadius = r;
        emit bottomRightRadiusChanged();
        markGroupDirty();
    }
}

void BlobRect::cornerRadii(float out[4]) const {
    BlobShape::cornerRadii(out);

    // Per-corner overrides, in the same order (TR, BR, BL, TL)
    const auto maxR = static_cast<float>(std::min(width(), height())) * 0.5f;
    const qreal overrides[4] = { m_topRightRadius, m_bottomRightRadius, m_bottomLeftRadius, m_topLeftRadius };
    for (int i = 0; i < 4; ++i) {
        if (overrides[i] >= 0)
            out[i] = std::min(static_cast<float>(overrides[i]), maxR);
    }
}

bool BlobRect::isExcluded(const BlobShape* other) const {
    return std::ranges::any_of(m_exclude, [other](const auto& ptr) {
        return ptr == other;
    });
}

QQmlListProperty<BlobRect> BlobRect::exclude() {
    return { this, nullptr, &excludeAppend, &excludeCount, &excludeAt, &excludeClear };
}

void BlobRect::excludeAppend(QQmlListProperty<BlobRect>* prop, BlobRect* rect) {
    auto* const self = static_cast<BlobRect*>(prop->object);
    self->m_exclude.append(rect);
    self->markGroupDirty();
    emit self->excludeChanged();
}

qsizetype BlobRect::excludeCount(QQmlListProperty<BlobRect>* prop) {
    const auto* self = static_cast<BlobRect*>(prop->object);
    return self->m_exclude.size();
}

BlobRect* BlobRect::excludeAt(QQmlListProperty<BlobRect>* prop, qsizetype index) {
    const auto* self = static_cast<BlobRect*>(prop->object);
    return self->m_exclude.at(index);
}

void BlobRect::excludeClear(QQmlListProperty<BlobRect>* prop) {
    auto* const self = static_cast<BlobRect*>(prop->object);
    if (self->m_exclude.isEmpty())
        return;
    self->m_exclude.clear();
    self->markGroupDirty();
    emit self->excludeChanged();
}

void BlobRect::checkAtRest(float speed) {
    constexpr float k_epsilon = 0.002f;
    const bool atRest = std::abs(m_dm00 - 1.0f) < k_epsilon && std::abs(m_dm01) < k_epsilon &&
                        std::abs(m_dm11 - 1.0f) < k_epsilon && std::abs(m_dmVel00) < k_epsilon &&
                        std::abs(m_dmVel01) < k_epsilon && std::abs(m_dmVel11) < k_epsilon && speed < 5.0f;

    if (atRest)
        resetDeform();
}

void BlobRect::resetDeform() {
    m_dm00 = 1.0f;
    m_dm01 = 0.0f;
    m_dm11 = 1.0f;
    m_dmVel00 = m_dmVel01 = m_dmVel11 = 0.0f;
    m_deformMatrix = QMatrix4x4(); // identity
    emit rawDeformMatrixChanged();
    updateCenteredDeformMatrix();
    m_physicsActive = false;
}

} // namespace caelestia::shell::blobs
