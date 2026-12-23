#pragma once

#include <qeasingcurve.h>
#include <qobject.h>
#include <qqmlintegration.h>

namespace caelestia::shell::components {

class CircularIndicatorManager : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(CircularIndicatorManager)

    Q_PROPERTY(qreal startFraction READ startFraction NOTIFY startFractionChanged)
    Q_PROPERTY(qreal endFraction READ endFraction NOTIFY endFractionChanged)
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)
    Q_PROPERTY(qreal completeEndProgress READ completeEndProgress WRITE setCompleteEndProgress NOTIFY
            completeEndProgressChanged)
    Q_PROPERTY(qreal duration READ duration CONSTANT)
    Q_PROPERTY(qreal completeEndDuration READ completeEndDuration CONSTANT)

public:
    explicit CircularIndicatorManager(QObject* parent = nullptr);

    [[nodiscard]] qreal startFraction() const;
    [[nodiscard]] qreal endFraction() const;

    [[nodiscard]] qreal progress() const;
    void setProgress(qreal progress);

    [[nodiscard]] qreal completeEndProgress() const;
    void setCompleteEndProgress(qreal progress);

    [[nodiscard]] static qreal duration();
    [[nodiscard]] static qreal completeEndDuration();

signals:
    void startFractionChanged();
    void endFractionChanged();
    void progressChanged();
    void completeEndProgressChanged();

private:
    QEasingCurve m_curve;

    qreal m_progress;
    qreal m_startFraction;
    qreal m_endFraction;
    qreal m_completeEndProgress;

    void update(qreal progress);
};

} // namespace caelestia::shell::components
