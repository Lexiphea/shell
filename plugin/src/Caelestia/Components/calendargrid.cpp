#include "calendargrid.hpp"

#include <qquickwindow.h>
#include <qsgtextnode.h>

namespace caelestia::shell::components {

CalendarGrid::CalendarGrid(QQuickItem* parent)
    : QQuickItem(parent) {
    setFlag(ItemHasContents);
    connect(this, &CalendarGrid::datesChanged, this, &CalendarGrid::update);
    connect(this, &CalendarGrid::appearanceChanged, this, &CalendarGrid::update);
}

QDate CalendarGrid::firstDay() const {
    const auto date = m_month.date();
    const QDate first(date.year(), date.month(), 1);
    return first.addDays(-((first.dayOfWeek() - m_locale.firstDayOfWeek() + 7) % 7));
}

int CalendarGrid::todayIndex() const {
    if (!m_month.isValid() || !m_today.isValid())
        return -1;
    const auto offset = firstDay().daysTo(m_today.date());
    return offset >= 0 && offset < 42 ? static_cast<int>(offset) : -1;
}

QString CalendarGrid::dateLabels() const {
    const auto first = firstDay();
    if (!first.isValid())
        return {};
    QStringList labels;
    labels.reserve(42);
    for (int i = 0; i < 42; ++i)
        labels.append(m_locale.toString(first.addDays(i), QLocale::LongFormat));
    return labels.join(u'\n');
}

void CalendarGrid::geometryChange(const QRectF& newGeometry, const QRectF& oldGeometry) {
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

QSGNode* CalendarGrid::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* /*data*/) {
    delete oldNode;
    if (!m_month.isValid() || width() <= 0 || m_cellHeight <= 0)
        return nullptr;

    auto* node = new QSGNode;
    const auto cellWidth = (width() - 6 * m_spacing) / 7;
    const auto first = firstDay();
    const int today = todayIndex();
    for (int i = 0; i < 42; ++i) {
        const int row = i / 7;
        const auto day = first.addDays(i);
        QTextLayout text(m_locale.toString(day.day()), m_font);
        text.beginLayout();
        const auto line = text.createLine();
        text.endLayout();
        auto color = day.dayOfWeek() >= Qt::Saturday ? m_weekend : m_weekday;
        if (day.month() != m_month.date().month() && i != today)
            color.setAlphaF(color.alphaF() * 0.4f);
        // Match the pixel-aligned anchors of a centered Qt Quick Text.
        const auto x = (i % 7) * (cellWidth + m_spacing) + qRound(cellWidth / 2) - qRound(line.naturalTextWidth() / 2);
        const auto y = row * (m_cellHeight + m_spacing) + qRound(m_cellHeight / 2) - qRound(line.height() / 2);
        // Center the advance inside the ink width, including overhanging digits.
        const auto bearing = (line.naturalTextWidth() - line.horizontalAdvance()) / 2;
        auto* label = window()->createTextNode();
        label->setRenderType(QSGTextNode::NativeRendering);
        label->setColor(color);
        QMatrix4x4 matrix;
        matrix.translate(static_cast<float>(x), static_cast<float>(y));
        label->setMatrix(matrix);
        label->addTextLayout({ bearing, 0 }, &text);
        node->appendChildNode(label);
    }
    return node;
}

} // namespace caelestia::shell::components
