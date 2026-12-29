#include "app/scoreview.h"

#include "render/painter.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QStyleHints>
#include <QWheelEvent>

namespace toccata {
namespace {
constexpr double normalSpace = 8; // pixels
}

ScoreView::ScoreView(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    connect(this, &ScoreView::colorsChanged, this, [this] {
        setFillColor(m_paper);
        update();
    });
    setFillColor(m_paper);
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

double ScoreView::space() const
{
    return normalSpace * (m_controller ? m_controller->view().zoom() : 1);
}

void ScoreView::updateLayout()
{
    m_layout = layoutScore(m_controller->editor().score(), std::max(50.0, width() / space()));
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
    const double limit = std::max(0.0, m_layout.height - height() / space());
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
    const double visible = height() / space();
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
        marker = QRectF(marker.topLeft() * space(), marker.size() * space());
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
    painter->scale(space(), space());
    painter->translate(0, -m_scroll);
    painter->setRenderHint(QPainter::Antialiasing);
    paintSelection(*painter);
    paintCursor(*painter);
    paintLayout(*painter, m_layout, {m_ink, {m_voice2Color, m_voice3Color, m_voice4Color, m_warningColor}});
    paintNextNote(*painter);
}

void ScoreView::paintSelection(QPainter& painter) const
{
    const auto& selection = m_controller->editor().doc.selection;
    if (!selection)
        return;
    QColor fill = m_editColor;
    fill.setAlpha(40);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    for (size_t i = 0; i < m_layout.systems.size(); ++i) {
        const System& system = m_layout.systems[i];
        const Moment first = std::max(selection->start, Moment{system.firstBar, 0});
        const Moment last = std::min(selection->end, Moment{system.lastBar + 1, 0});
        if (first >= last)
            continue;
        const double left = first.offset == Fraction(0) ? m_layout.barStart[first.bar] : m_layout.xAt(first) - 0.4;
        const double right = last.offset == Fraction(0) ? m_layout.barEnd[last.bar - 1] : m_layout.xAt(last) - 0.4;
        const double top = system.staffTops[selection->staff] - 1.5;
        painter.drawRect(QRectF(left, top, right - left, system.staffTops[selection->lastStaff()] + 5.5 - top));
    }
}

void ScoreView::paintCursor(QPainter& painter) const
{
    const Editor& editor = m_controller->editor();
    const Moment at = editor.doc.cursor;
    if (m_layout.systems.empty())
        return;
    // Nothing is there yet at the end of the score, or in a voice that is about to start.
    const bool atEnd = at.bar >= editor.score().barCount();
    const Slot* slot = m_layout.slotAt(editor.doc.staff, at, editor.doc.voice);
    const bool found = slot && slot->at == at;
    const double top = m_layout.systems[size_t(m_layout.systemOf(at.bar))].staffTops[size_t(editor.doc.staff)];
    const double left = found ? slot->x : m_layout.xAt(at);
    if (editor.mode == Mode::Write) {
        const double x = atEnd ? m_layout.barEnd.back() + 0.6
            : at.offset == Fraction(0) ? std::min(left, m_layout.musicStart[at.bar] + 1.2) - 0.5
                                       : left - 0.5;
        painter.setPen(QPen(m_writeColor, 0.3));
        painter.drawLine(QPointF(x, top - 2), QPointF(x, top + 6));
        painter.drawLine(QPointF(x - 0.6, top - 2), QPointF(x + 0.6, top - 2));
        painter.drawLine(QPointF(x - 0.6, top + 6), QPointF(x + 0.6, top + 6));
    } else {
        QColor fill = m_editColor;
        fill.setAlpha(45);
        painter.setPen(QPen(m_editColor, 0.12));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(left - 0.4, top - 2, 2.2, 8), 0.4, 0.4);
    }
}

void ScoreView::keyPressEvent(QKeyEvent* event)
{
    // Typing hides the note under the mouse pointer.
    if (m_pointer) {
        m_pointer.reset();
        update();
    }
    event->setAccepted(m_controller && m_controller->handleKey(*event));
}

std::optional<Layout::Hit> ScoreView::hitAt(QPointF position) const
{
    // While writing, only the current voice counts.
    const bool writing = m_controller->writing();
    return m_layout.hitTest({position.x() / space(), position.y() / space() + m_scroll},
                            writing ? std::optional(m_controller->editor().doc.voice) : std::nullopt);
}

Moment ScoreView::writePlace(const Layout::Hit& hit) const
{
    const Editor& editor = m_controller->editor();
    const Fraction step = Duration{editor.inputDuration.value, 0}.length();
    const Event* event = eventAt(editor.score(), hit.staff, editor.doc.voice, hit.at);
    if (event && (event->length() <= step || event->triplet))
        return hit.at;
    // Inside something longer, go by the length of the next note.
    const Fraction place = step * Fraction(int64_t(hit.time / step.toDouble() + 1e-6));
    return {hit.at.bar, std::max(place, hit.at.offset)};
}

void ScoreView::placeCursor(QPointF position, bool extend)
{
    const auto hit = hitAt(position);
    if (!hit)
        return;
    const Document& doc = m_controller->editor().doc;
    if (extend && doc.selection && doc.staff == hit->staff && doc.cursor == hit->at)
        return;
    Args args{{"staff", std::to_string(hit->staff)},
              {"bar", std::to_string(hit->at.bar)},
              {"offset", std::to_string(hit->at.offset.num()) + "/" + std::to_string(hit->at.offset.den())}};
    if (extend)
        args.set("extend", "1");
    else
        args.set("voice", std::to_string(hit->voice));
    m_controller->perform("cursor.place", args);
}

void ScoreView::mousePressEvent(QMouseEvent* event)
{
    if (!m_controller || m_controller->asking() || m_controller->overlay() != Controller::NoOverlay)
        return;
    forceActiveFocus();
    m_pressed = event->position();
    m_dragging = false;
    if (!m_controller->writing()) {
        placeCursor(m_pressed, event->modifiers().testFlag(Qt::ShiftModifier));
        return;
    }
    const auto hit = hitAt(m_pressed);
    if (!hit)
        return;
    const Moment at = writePlace(*hit);
    const Instrument& instrument = m_controller->editor().score().staves[hit->staff]->instrument;
    m_controller->perform("note.place",
                          {{"staff", std::to_string(hit->staff)},
                           {"bar", std::to_string(at.bar)},
                           {"offset", std::to_string(at.offset.num()) + "/" + std::to_string(at.offset.den())},
                           {"position", std::to_string(middleLine(instrument.clef) + hit->fromMiddle)}});
}

void ScoreView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_controller || m_controller->writing() || m_controller->asking())
        return;
    // A click can scroll the score, so a small movement must not count as a drag to somewhere else.
    if ((event->position() - m_pressed).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance())
        m_dragging = true;
    if (m_dragging)
        placeCursor(event->position(), true);
}

void ScoreView::hoverMoveEvent(QHoverEvent* event)
{
    m_pointer = event->position();
    if (m_controller && m_controller->writing())
        update();
}

void ScoreView::hoverLeaveEvent(QHoverEvent*)
{
    m_pointer.reset();
    update();
}

void ScoreView::paintNextNote(QPainter& painter) const
{
    if (!m_pointer || !m_controller->writing() || m_controller->asking())
        return;
    const auto hit = hitAt(*m_pointer);
    if (!hit)
        return;
    const Moment at = writePlace(*hit);
    const NoteValue value = m_controller->editor().inputDuration.value;
    const double x = m_layout.xAt(at);
    const double top = m_layout.systems[size_t(m_layout.systemOf(at.bar))].staffTops[size_t(hit->staff)];
    const double y = 2 - hit->fromMiddle * 0.5;
    Layout note;
    note.glyphs.push_back({value == NoteValue::Whole ? U'\uE0A2' : value == NoteValue::Half ? U'\uE0A3' : U'\uE0A4', {x, top + y}});
    for (double ledger = -1; ledger >= y; --ledger)
        note.lines.push_back({{x - 0.4, top + ledger}, {x + 1.6, top + ledger}, 0.16});
    for (double ledger = 5; ledger <= y; ++ledger)
        note.lines.push_back({{x - 0.4, top + ledger}, {x + 1.6, top + ledger}, 0.16});
    QColor faint = m_writeColor;
    faint.setAlpha(140);
    paintLayout(painter, note, {faint});
}

void ScoreView::wheelEvent(QWheelEvent* event)
{
    if (event->modifiers().testFlag(Qt::ControlModifier)) {
        m_wheel += event->angleDelta().y(); // touchpads send many small steps
        if (std::abs(m_wheel) >= 120) {
            m_controller->perform("view.zoom", {{"by", m_wheel > 0 ? "1" : "-1"}});
            m_wheel = 0;
        }
        return;
    }
    scrollTo(m_scroll - event->angleDelta().y() / 120.0 * 6);
    updatePlayMarker();
}

} // namespace toccata
