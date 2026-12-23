#pragma once

#include <qdatetime.h>
#include <qfont.h>
#include <qlocale.h>
#include <qquickitem.h>

namespace caelestia::shell::components {

// All six weeks use the same typeface. Only the month navigation above the grid is interactive.
class CalendarGrid : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QDateTime month MEMBER m_month NOTIFY datesChanged)
    Q_PROPERTY(QDateTime today MEMBER m_today NOTIFY datesChanged)
    Q_PROPERTY(QLocale locale MEMBER m_locale NOTIFY datesChanged)
    Q_PROPERTY(int todayIndex READ todayIndex NOTIFY datesChanged)
    Q_PROPERTY(QString dateLabels READ dateLabels NOTIFY datesChanged)
    Q_PROPERTY(QFont font MEMBER m_font NOTIFY appearanceChanged)
    Q_PROPERTY(QColor weekdayColor MEMBER m_weekday NOTIFY appearanceChanged)
    Q_PROPERTY(QColor weekendColor MEMBER m_weekend NOTIFY appearanceChanged)
    Q_PROPERTY(qreal spacing MEMBER m_spacing NOTIFY appearanceChanged)
    Q_PROPERTY(qreal cellHeight MEMBER m_cellHeight NOTIFY appearanceChanged)

public:
    explicit CalendarGrid(QQuickItem* parent = nullptr);
    [[nodiscard]] int todayIndex() const;
    [[nodiscard]] QString dateLabels() const;

signals:
    void datesChanged();
    void appearanceChanged();

protected:
    void geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) override;
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    [[nodiscard]] QDate firstDay() const;
    QDateTime m_month;
    QDateTime m_today;
    QLocale m_locale;
    QFont m_font;
    QColor m_weekday;
    QColor m_weekend;
    qreal m_spacing = 0;
    qreal m_cellHeight = 0;
};

} // namespace caelestia::shell::components
