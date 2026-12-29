#include "app/scoreview.h"

#include "render/painter.h"

#include <QKeyEvent>
#include <QPainter>
#include <QWheelEvent>

namespace toccata {
namespace {
constexpr double pixelsPerSpace = 8;
const QColor editColor(0, 90, 181);   // blue
const QColor writeColor(196, 77, 0);  // orange; the cursor's shape differs too
}

ScoreView::ScoreView(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setActiveFocusOnTab(true);
    setFillColor(Qt::white);
    m_playTimer.setInterval(16);
    connect(&m_playTimer, &QTimer::timeout, this, &ScoreView::updatePlayMarker);
}

void ScoreView::setController(Controller* controller)
{
    if (m_controller == controller)
        return;
    if (m_controller)
        m_controller->disconnect(this);
    m_controller = controller;
    if (m_controller)
        connect(m_controller, &Controller::changed, this, &ScoreView::refresh);
    refresh();
    Q_EMIT controllerChanged();
}

void ScoreView::geometryChange(const QRectF& now, const QRectF& before)
{
    QQuickPaintedItem::geometryChange(now, before);
    if (now.size() != before.size())
        refresh();
}

void ScoreView::updateLayout()
{
    m_layout = layoutScore(m_controller->editor().score(), std::max(50.0, width() / pixelsPerSpace));
}

void ScoreView::refresh()
{
    if (!m_controller || width() <= 0 || height() <= 0)
        return;
    updateLayout();
    const Document& doc = m_controller->editor().doc;
    if (m_controller->playing()) {
        if (!m_playTimer.isActive())
            m_playTimer.start();
    } else {
        m_playTimer.stop();
        showSystem(m_layout.systemOf(std::min(doc.cursor.bar, doc.score.barCount() - 1)));
    }
    updatePlayMarker();
    update();
}

void ScoreView::scrollTo(double top)
{
    const double limit = std::max(0.0, m_layout.height - height() / pixelsPerSpace);
    const double scroll = std::clamp(top, 0.0, limit);
    if (scroll == m_scroll)
        return;
    m_scroll = scroll;
    update();
}

void ScoreView::showSystem(int system)
{
    if (system < 0)
        return;
    const System& s = m_layout.systems[system];
    const double visible = height() / pixelsPerSpace;
    const double from = std::min(s.top - 5, s.highest - 1);
    const double to = std::max(s.bottom + 5, s.lowest + 1);
    if (from < m_scroll)
        scrollTo(from);
    else if (to > m_scroll + visible)
        scrollTo(std::min(from, to - visible));
    else
        scrollTo(m_scroll); // the score may have become shorter
}

void ScoreView::updatePlayMarker()
{
    QRectF marker;
    if (m_controller && m_controller->playing()) {
        const Moment at = m_controller->playPosition();
        const int system = m_layout.systemOf(at.bar);
        showSystem(system);
        const System& s = m_layout.systems[system];
        marker = QRectF(m_layout.xAt(at), s.top - 1.5 - m_scroll, 0.25, s.bottom - s.top + 3);
        marker = QRectF(marker.topLeft() * pixelsPerSpace, marker.size() * pixelsPerSpace);
    }
    if (marker == m_playMarker)
        return;
    m_playMarker = marker;
    Q_EMIT playMarkerChanged();
}

void ScoreView::paint(QPainter* painter)
{
    if (!m_controller)
        return;
    painter->scale(pixelsPerSpace, pixelsPerSpace);
    painter->translate(0, -m_scroll);
    painter->setRenderHint(QPainter::Antialiasing);
    paintSelection(*painter);
    paintCursor(*painter);
    paintLayout(*painter, m_layout, {});
}

void ScoreView::paintSelection(QPainter& painter) const
{
    const auto& selection = m_controller->editor().doc.selection;
    if (!selection)
        return;
    QColor fill = editColor;
    fill.setAlpha(40);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    for (size_t i = 0; i < m_layout.systems.size(); ++i) {
        const System& system = m_layout.systems[i];
        const Moment first = std::max(selection->start, Moment{system.firstBar, 0});
        const Moment last = std::min(selection->end, Moment{system.lastBar + 1, 0});
        if (first >= last)
            continue;
        const Slot* slot = m_layout.slotAt(selection->staff, first);
        const double left = first.offset == Fraction(0) ? m_layout.barStart[first.bar] : slot->x - 0.4;
        const double right = last.offset == Fraction(0) ? m_layout.barEnd[last.bar - 1]
                                                        : m_layout.slotAt(selection->staff, last)->x - 0.4;
        painter.drawRect(QRectF(left, slot->top - 1.5, right - left, 7));
    }
}

void ScoreView::paintCursor(QPainter& painter) const
{
    const Editor& editor = m_controller->editor();
    const Moment at = editor.doc.cursor;
    const Slot* slot = m_layout.slotAt(editor.doc.staff, at);
    if (!slot)
        return;
    if (editor.mode == Mode::Write) {
        const bool atEnd = at.bar >= editor.score().barCount();
        const double x = atEnd ? m_layout.barEnd.back() + 0.6
            : at.offset == Fraction(0) ? std::min(slot->x, m_layout.barStart[at.bar] + 1.2) - 0.5
                                       : slot->x - 0.5;
        painter.setPen(QPen(writeColor, 0.3));
        painter.drawLine(QPointF(x, slot->top - 2), QPointF(x, slot->top + 6));
        painter.drawLine(QPointF(x - 0.6, slot->top - 2), QPointF(x + 0.6, slot->top - 2));
        painter.drawLine(QPointF(x - 0.6, slot->top + 6), QPointF(x + 0.6, slot->top + 6));
    } else {
        QColor fill = editColor;
        fill.setAlpha(45);
        painter.setPen(QPen(editColor, 0.12));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(slot->x - 0.4, slot->top - 2, 2.2, 8), 0.4, 0.4);
    }
}

void ScoreView::keyPressEvent(QKeyEvent* event)
{
    event->setAccepted(m_controller && m_controller->handleKey(*event));
}

void ScoreView::wheelEvent(QWheelEvent* event)
{
    scrollTo(m_scroll - event->angleDelta().y() / 120.0 * 6);
    updatePlayMarker();
}

} // namespace toccata
