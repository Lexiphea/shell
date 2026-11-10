#include "circularindicatormanager.hpp"

#include <qeasingcurve.h>
#include <qpoint.h>

namespace {

constexpr qint32 k_totalCycles = 4;
constexpr qint32 k_totalDurationInMs = 5400;
constexpr qint32 k_durationToExpandInMs = 667;
constexpr qint32 k_durationToCollapseInMs = 667;
constexpr qint32 k_durationToCompleteEndInMs = 333;
constexpr qint32 k_tailDegreesOffset = -20;
constexpr qint32 k_extraDegreesPerCycle = 250;
constexpr qint32 k_constantRotationDegrees = 1520;

constexpr std::array<qint32, k_totalCycles> k_delayToExpandInMs = { 0, 1350, 2700, 4050 };
constexpr std::array<qint32, k_totalCycles> k_delayToCollapseInMs = { 667, 2017, 3367, 4717 };

inline qreal getFractionInRange(qreal playtime, qreal start, qreal duration) {
    const auto fraction = (playtime - start) / duration;
    return std::clamp(fraction, 0.0, 1.0);
}

} // namespace

namespace caelestia::shell::components {

CircularIndicatorManager::CircularIndicatorManager(QObject* parent)
    : QObject(parent)
    , m_curve(QEasingCurve(QEasingCurve::BezierSpline))
    , m_progress(0)
    , m_startFraction(0)
    , m_endFraction(0)
    , m_completeEndProgress(0) {
    // Fast out slow in
    m_curve.addCubicBezierSegment({ 0.4, 0.0 }, { 0.2, 1.0 }, { 1.0, 1.0 });
}

qreal CircularIndicatorManager::startFraction() const {
    return m_startFraction;
}

qreal CircularIndicatorManager::endFraction() const {
    return m_endFraction;
}

qreal CircularIndicatorManager::progress() const {
    return m_progress;
}

void CircularIndicatorManager::setProgress(qreal progress) {
    update(progress);
}

qreal CircularIndicatorManager::duration() const {
    return k_totalDurationInMs;
}

qreal CircularIndicatorManager::completeEndDuration() const {
    return k_durationToCompleteEndInMs;
}

qreal CircularIndicatorManager::completeEndProgress() const {
    return m_completeEndProgress;
}

void CircularIndicatorManager::setCompleteEndProgress(qreal progress) {
    if (qFuzzyCompare(m_completeEndProgress + 1.0, progress + 1.0)) {
        return;
    }

    m_completeEndProgress = progress;
    emit completeEndProgressChanged();

    update(m_progress);
}

void CircularIndicatorManager::update(qreal progress) {
    if (qFuzzyCompare(m_progress + 1.0, progress + 1.0)) {
        return;
    }

    const auto playtime = progress * k_totalDurationInMs;
    const auto oldStart = m_startFraction;
    const auto oldEnd = m_endFraction;

    // Adds constant rotation to segment positions.
    m_startFraction = k_constantRotationDegrees * progress + k_tailDegreesOffset;
    m_endFraction = k_constantRotationDegrees * progress;

    // Adds cycle specific rotation to segment positions.
    for (size_t cycleIndex = 0; cycleIndex < k_totalCycles; ++cycleIndex) {
        // While expanding.
        qreal fraction = getFractionInRange(playtime, k_delayToExpandInMs[cycleIndex], k_durationToExpandInMs);
        m_endFraction += m_curve.valueForProgress(fraction) * k_extraDegreesPerCycle;

        // While collapsing.
        fraction = getFractionInRange(playtime, k_delayToCollapseInMs[cycleIndex], k_durationToCollapseInMs);
        m_startFraction += m_curve.valueForProgress(fraction) * k_extraDegreesPerCycle;
    }

    // Closes the gap between head and tail for complete end.
    m_startFraction += (m_endFraction - m_startFraction) * m_completeEndProgress;

    m_startFraction /= 360.0;
    m_endFraction /= 360.0;

    if (!qFuzzyCompare(m_startFraction + 1.0, oldStart + 1.0))
        emit startFractionChanged();
    if (!qFuzzyCompare(m_endFraction + 1.0, oldEnd + 1.0))
        emit endFractionChanged();

    m_progress = progress;
    emit progressChanged();
}

} // namespace caelestia::shell::components
