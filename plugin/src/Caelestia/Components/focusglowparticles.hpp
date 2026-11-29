#pragma once

#include <qcolor.h>
#include <qobject.h>
#include <qpoint.h>
#include <qqmlintegration.h>
#include <qquickitem.h>
#include <qrect.h>
#include <qvector.h>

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
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(qreal targetTime READ targetTime NOTIFY targetTimeChanged)

public:
    explicit FocusGlowParticles(QQuickItem* parent = nullptr);

    Q_INVOKABLE void startTransition(
        const QRectF& fromRect,
        const QRectF& toRect,
        qreal currentTime,
        const QPointF& scrollDelta = QPointF(0.0, 0.0),
        qreal durationSec = 0.54
    );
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

    [[nodiscard]] bool active() const;
    [[nodiscard]] qreal targetTime() const;

signals:
    void inkChanged();
    void cellChanged();
    void dotSizeChanged();
    void cornerChanged();
    void falloffChanged();
    void reachChanged();
    void activeChanged();
    void targetTimeChanged();
    void finished();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    struct Particle {
        float x = 0.0f;
        float y = 0.0f;
        float prevX = 0.0f;
        float prevY = 0.0f;
        float startX = 0.0f;
        float startY = 0.0f;
        float targetX = 0.0f;
        float targetY = 0.0f;
        float carryVx = 0.0f;
        float carryVy = 0.0f;
        float scatterX = 0.0f;
        float scatterY = 0.0f;
        float arcX = 0.0f;
        float arcY = 0.0f;
        float scrollSpread = 0.0f;
        float sideBias = 0.0f;
        float edgeCenter = 0.0f;
        float delay = 0.0f;
        float duration = 0.3f;
        float alpha = 1.0f;
        bool fadingIn = false;
        bool fadingOut = false;
    };

    struct SampledDot {
        float x;
        float y;
        float u;
        float nx;
        float ny;
    };

    QVector<SampledDot> sampleRingCells(const QRectF& rect, double time) const;
    void setActive(bool active);
    void setTargetTime(qreal t);

    QColor m_ink = QColor::fromRgb(0xe4, 0xe0, 0xd8);
    qreal m_cell = 2.0;
    qreal m_dotSize = 1.0;
    qreal m_corner = 4.0;
    qreal m_falloff = 3.8;
    qreal m_reach = 15.0;

    bool m_active = false;
    bool m_firstTick = false;
    qreal m_targetTime = 0.0;
    double m_elapsed = 0.0;
    double m_maxEnd = 0.0;
    double m_flowSeed = 0.0;
    float m_scrollKickX = 0.0f;
    float m_scrollKickY = 0.0f;
    float m_scrollMag = 0.0f;
    QVector<Particle> m_particles;
};

} // namespace caelestia::shell::components
