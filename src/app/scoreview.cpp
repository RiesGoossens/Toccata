#include "app/scoreview.h"

#include "render/painter.h"

#include <QGuiApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QStyleHints>
#include <QWheelEvent>
#include <cmath>

namespace toccata {
namespace {
// At normal zoom a staff of 6 mm, the usual size, has 8 pixels between its lines.
constexpr double normalPixelsPerMm = 16 / 3.0;
constexpr double deskMargin = 24; // pixels around and between the pages
}

ScoreView::ScoreView(QQuickItem* parent) : QQuickPaintedItem(parent)
{
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptHoverEvents(true);
    connect(this, &ScoreView::colorsChanged, this, [this] {
        setFillColor(m_desk);
        update();
    });
    setFillColor(m_desk);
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

double ScoreView::pixelsPerMm() const
{
    return normalPixelsPerMm * (m_controller ? m_controller->view().zoom() : 1);
}

double ScoreView::space() const { return m_book.staff / 4 * pixelsPerMm(); }

int ScoreView::pageAt(double y) const
{
    return std::clamp(int(std::floor(y / m_book.layout.pageHeight)), 0, std::max(0, m_book.layout.pages - 1));
}

QSizeF ScoreView::content() const
{
    const QSizeF sheet = m_format.paper * pixelsPerMm();
    return {sheet.width() + 2 * deskMargin, m_book.layout.pages * (sheet.height() + deskMargin) + deskMargin};
}

QRectF ScoreView::pageRect(int page) const
{
    const QSizeF sheet = m_format.paper * pixelsPerMm();
    const double left = std::max(deskMargin, std::round((width() - sheet.width()) / 2)) - m_scroll.x();
    return {QPointF(left, deskMargin + page * (sheet.height() + deskMargin) - m_scroll.y()), sheet};
}

QPointF ScoreView::pageStart(int page) const
{
    constexpr double margin = PrintScreen::margin;
    return pageRect(page).topLeft() + QPointF(margin, margin) * pixelsPerMm();
}

QPointF ScoreView::toItem(Point p) const
{
    const int page = pageAt(p.y);
    return pageStart(page) + QPointF(p.x, p.y - page * m_book.layout.pageHeight) * space();
}

std::optional<Point> ScoreView::toLayout(QPointF position) const
{
    for (int page = 0; page < m_book.layout.pages; ++page) {
        if (!pageRect(page).contains(position))
            continue;
        const QPointF p = (position - pageStart(page)) / space();
        // The margins belong to this page, not to the one before or after it.
        const double height = m_book.layout.pageHeight;
        return Point{p.x(), page * height + std::clamp(p.y(), 0.0, height - 0.01)};
    }
    return std::nullopt;
}

void ScoreView::updateLayout()
{
    const Score score = m_controller->shownScore();
    const PrintScreen::Format format = m_controller->paper().scoreFormat();
    if (m_laidOut && m_laidOut->isSameVersion(score) && m_format == format)
        return;
    m_held.reset(); // the score changed under it
    m_book = m_controller->paper().scoreBook(score);
    m_laidOut = score;
    m_format = format;
}

void ScoreView::refresh()
{
    if (!m_controller || width() <= 0 || height() <= 0)
        return;
    const Document& doc = m_controller->editor().doc;
    if (const int id = m_controller->scoreId(); id != m_scoreId) {
        std::erase_if(m_others, [this](const auto& other) { return !m_controller->isOpen(other.first); });
        m_others[m_scoreId] = m_placed;
        const auto known = m_others.find(id);
        m_placed = known == m_others.end() ? QPointF() : known->second;
        m_shown = {doc.staff, doc.cursor, doc.score, m_controller->view().zoom()}; // it did not move
        m_scoreId = id;
    }
    updateLayout();
    const ScoreText* text = m_controller->input().typing();
    m_typing.reset();
    if (text && m_book.layout.pageHeight > 0) {
        m_typing = text->isHeading() ? (text->kind() == PromptKind::Title ? layout().title : layout().composer) : layout().textPlace(text->mark());
        m_typing->at.x += 5 * text->pastEnd();
    }
    if (m_controller->playing()) {
        if (!m_playTimer.isActive())
            m_playTimer.start();
    } else {
        m_playTimer.stop();
        const double zoom = m_controller->view().zoom();
        const bool moved = !(m_shown.score && m_shown.score->isSameVersion(doc.score) && m_shown.staff == doc.staff
                             && m_shown.cursor == doc.cursor && m_shown.zoom == zoom);
        m_scroll = moved ? m_scroll : m_placed;
        // While a text is typed, its place counts.
        const Moment at = !text ? doc.cursor : text->isHeading() ? Moment{} : text->mark().at;
        const int staff = !text ? doc.staff : text->isHeading() ? 0 : text->mark().staff;
        showPlace(layout().systemOf(std::min(at.bar, doc.score.barCount() - 1)), staff, layout().xAt(at));
        if (moved) {
            m_placed = m_scroll;
            m_shown = {doc.staff, doc.cursor, doc.score, zoom};
        }
    }
    updatePlayMarker();
    update();
}

void ScoreView::scrollTo(QPointF corner)
{
    moveTo(corner);
    m_placed = m_scroll;
}

void ScoreView::moveTo(QPointF corner)
{
    const QSizeF all = content();
    const QPointF to(std::round(std::clamp(corner.x(), 0.0, std::max(0.0, all.width() - width()))),
                     std::round(std::clamp(corner.y(), 0.0, std::max(0.0, all.height() - height()))));
    if (to != m_scroll) {
        m_scroll = to;
        update();
    }
    Q_EMIT scrollChanged(); // the size may be different
}

void ScoreView::showPlace(int index, int staff, double x)
{
    if (index < 0)
        return;
    const System& s = layout().systems[size_t(index)];
    const int page = pageAt(s.top);
    const auto down = [&](double y) { return pageStart(page).y() + (y - page * layout().pageHeight) * space() + m_scroll.y(); };
    const auto fit = [](double now, double from, double to, double size) {
        if (from < now || to - from > size)
            return from;
        return to > now + size ? to - size : now;
    };
    // The first line of a page comes with the top of the paper and what is written there.
    const bool isFirst = index == 0 || pageAt(layout().systems[size_t(index) - 1].top) != page;
    double from = isFirst ? pageRect(page).top() + m_scroll.y() - deskMargin : down(std::min(s.top - 5, s.highest - 1));
    const double to = down(std::max(s.bottom + 5, s.lowest + 1));
    if (to - from > height())
        from = down(std::min(s.top - 5, s.highest - 1));
    double top = fit(m_scroll.y(), from, to, height());
    if (to - from > height()) {
        const double line = s.staffTops[size_t(staff)];
        top = fit(m_scroll.y(), down(line - 6), down(line + 10), height());
    }
    const double sheet = pageRect(page).left() + m_scroll.x() - deskMargin;
    const double at = pageStart(page).x() + x * space() + m_scroll.x();
    // Near the start of a line, the clef and the names come into view too.
    const double left = at - sheet < width() * 0.8 ? sheet : at - 8 * space();
    moveTo({fit(m_scroll.x(), left, at + 8 * space(), width()), top});
}

void ScoreView::updatePlayMarker()
{
    QRectF marker;
    if (m_controller && m_controller->playing()) {
        const Moment at = m_controller->playPosition();
        const int system = layout().systemOf(at.bar);
        const double x = layout().xAt(at);
        showPlace(system, m_controller->editor().doc.staff, x);
        m_placed = m_scroll;
        const System& s = layout().systems[size_t(system)];
        const QPointF top = toItem({x, s.top}) - QPointF(0, 1.5 * space());
        marker = QRectF(top, QSizeF(0.25, s.bottom - s.top + 3) * space());
    }
    if (marker == m_playMarker)
        return;
    m_playMarker = marker;
    Q_EMIT playMarkerChanged();
}

QRectF ScoreView::typingArea() const
{
    const ScoreText* text = m_controller ? m_controller->input().typing() : nullptr;
    if (!text || !m_typing)
        return {};
    const QPointF at = toItem(m_typing->at);
    const double size = m_typing->size * space();
    QRectF out(at.x(), at.y() - size, 0, size * 1.3);
    if (const PlacedMark* mark = text->isHeading() || text->pastEnd() ? nullptr : layout().placedMark(text->mark()))
        out = QRectF(toItem({mark->left, mark->top}), toItem({mark->right, mark->bottom}));
    return out;
}

QRectF ScoreView::cursorArea() const
{
    if (!m_controller || layout().systems.empty())
        return {};
    const Document& doc = m_controller->editor().doc;
    const System& system = layout().systems[size_t(layout().systemOf(doc.cursor.bar))];
    const Point top{layout().xAt(doc.cursor), system.staffTops[size_t(doc.staff)]};
    return {toItem(top) - QPointF(1, 3) * space(), QSizeF(4, 10) * space()};
}

void ScoreView::paint(QPainter* painter)
{
    if (!m_controller || m_book.layout.pageHeight <= 0)
        return;
    for (int page = 0; page < layout().pages; ++page) {
        const QRectF sheet = pageRect(page);
        if (sheet.bottom() < 0 || sheet.top() > height())
            continue;
        painter->setRenderHint(QPainter::Antialiasing, false);
        painter->fillRect(sheet.translated(3, 3), QColor(0, 0, 0, 28));
        painter->fillRect(sheet, m_paper);
        painter->setPen(m_edge);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(sheet);
        painter->save();
        painter->setClipRect(sheet);
        painter->setRenderHint(QPainter::Antialiasing);
        painter->translate(pageStart(page));
        painter->scale(space(), space());
        painter->save();
        painter->translate(0, -page * layout().pageHeight);
        paintSelection(*painter, page);
        paintCursor(*painter, page);
        paintMark(*painter, page);
        painter->restore();
        paintPage(*painter, layout(), page, {m_ink, {m_voice2Color, m_voice3Color, m_voice4Color, m_warningColor}});
        painter->translate(0, -page * layout().pageHeight);
        paintNextNote(*painter, page);
        painter->restore();
    }
}

void ScoreView::paintSelection(QPainter& painter, int page) const
{
    const auto& selection = m_controller->editor().doc.selection;
    if (!selection)
        return;
    QColor fill = m_editColor;
    fill.setAlpha(40);
    painter.setPen(Qt::NoPen);
    painter.setBrush(fill);
    for (size_t i = 0; i < layout().systems.size(); ++i) {
        const System& system = layout().systems[i];
        const Moment first = std::max(selection->start, Moment{system.firstBar, 0});
        const Moment last = std::min(selection->end, Moment{system.lastBar + 1, 0});
        if (first >= last || pageAt(system.top) != page)
            continue;
        const double left = first.offset == Fraction(0) ? layout().barStart[first.bar] : layout().xAt(first) - 0.4;
        const double right = last.offset == Fraction(0) ? layout().barEnd[last.bar - 1] : layout().xAt(last) - 0.4;
        const double top = system.staffTops[selection->staff] - 1.5;
        painter.drawRect(QRectF(left, top, right - left, system.staffTops[selection->lastStaff()] + 5.5 - top));
    }
}

void ScoreView::paintCursor(QPainter& painter, int page) const
{
    const Editor& editor = m_controller->editor();
    const Moment at = editor.doc.cursor;
    if (layout().systems.empty() || editor.doc.mark)
        return;
    // Nothing is there yet at the end of the score, or in a voice that is about to start.
    const bool atEnd = at.bar >= editor.score().barCount();
    const Slot* slot = layout().slotAt(editor.doc.staff, at, editor.doc.voice);
    const bool found = slot && slot->at == at;
    const double top = layout().systems[size_t(layout().systemOf(at.bar))].staffTops[size_t(editor.doc.staff)];
    if (pageAt(top) != page)
        return;
    const double left = found ? slot->x : layout().xAt(at);
    if (editor.mode == Mode::Write) {
        const double x = atEnd ? layout().barEnd.back() + 0.6
            : at.offset == Fraction(0) ? std::min(left, layout().musicStart[at.bar] + 1.2) - 0.5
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

// A frame around the chosen marking, and while it is dragged, a line at its standard height.
void ScoreView::paintMark(QPainter& painter, int page) const
{
    const auto& chosen = m_held ? std::optional(m_held->shown) : m_controller->editor().doc.mark;
    if (!chosen)
        return;
    for (const PlacedMark& mark : layout().marks) {
        if (mark.ref != *chosen)
            continue;
        const System& system = layout().systems[size_t(mark.system)];
        if (pageAt(system.top) != page)
            continue;
        if (m_held && m_dragging) {
            const bool snapped = std::abs(mark.y - mark.standard) < 0.01;
            painter.setPen(QPen(m_editColor, snapped ? 0.12 : 0.08, snapped ? Qt::SolidLine : Qt::DashLine));
            const double left = mark.ref.kind == MarkRef::Sign ? mark.left - 3 : layout().barStart[size_t(system.firstBar)];
            const double right = mark.ref.kind == MarkRef::Sign ? mark.right + 3 : layout().barEnd[size_t(system.lastBar)];
            painter.drawLine(QPointF(left, mark.standard), QPointF(right, mark.standard));
        }
        QColor fill = m_editColor;
        fill.setAlpha(45);
        painter.setPen(QPen(m_editColor, 0.12));
        painter.setBrush(fill);
        painter.drawRoundedRect(QRectF(QPointF(mark.left - 0.4, mark.top - 0.3), QPointF(mark.right + 0.4, mark.bottom + 0.3)), 0.4, 0.4);
    }
}

void ScoreView::keyPressEvent(QKeyEvent* event)
{
    if (m_held && m_dragging) {
        event->accept();
        if (event->key() == Qt::Key_Escape) // it stays where it was
            endDrag();
        return;
    }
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
    const auto place = toLayout(position);
    if (!place)
        return std::nullopt;
    return layout().hitTest(*place, writing ? std::optional(m_controller->editor().doc.voice) : std::nullopt);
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
    if (!m_controller || (m_controller->asking() && !m_controller->typing()) || m_controller->overlay() != Controller::NoOverlay)
        return;
    if (m_controller->typing()) {
        // A click next to the text is done with it, and only that, because the music can move.
        m_controller->finishTyping();
        m_pressed = {};
        m_dragging = false;
        return;
    }
    forceActiveFocus();
    m_pressed = event->position();
    m_dragging = false;
    if (!m_controller->writing()) {
        const bool extend = event->modifiers().testFlag(Qt::ShiftModifier);
        const auto place = toLayout(m_pressed);
        const PlacedMark* found = place && !extend ? layout().markAt(*place) : nullptr;
        if (!found) {
            placeCursor(m_pressed, extend);
            return;
        }
        const PlacedMark mark = *found;
        const QPointF scroll = m_scroll;
        m_controller->perform("mark.select", markArgs(mark.ref));
        m_pressed -= m_scroll - scroll; // choosing it can scroll the score
        m_held = Held{mark, m_book, {mark.ref.at, 0}, mark.ref};
        m_held->landing.lift = liftOf(m_controller->editor().score(), mark.ref);
        return;
    }
    const auto hit = hitAt(m_pressed);
    if (!hit)
        return;
    const Moment at = writePlace(*hit);
    const int middle = m_controller->editor().score().middleLineAt(hit->staff, at);
    m_controller->perform("note.place",
                          {{"staff", std::to_string(hit->staff)},
                           {"bar", std::to_string(at.bar)},
                           {"offset", std::to_string(at.offset.num()) + "/" + std::to_string(at.offset.den())},
                           {"position", std::to_string(middle + hit->fromMiddle)}});
}

void ScoreView::mouseMoveEvent(QMouseEvent* event)
{
    if (!m_controller || m_controller->writing() || m_controller->asking() || m_pressed.isNull())
        return;
    // A click can scroll the score, so a small movement must not count as a drag to somewhere else.
    if ((event->position() - m_pressed).manhattanLength() >= QGuiApplication::styleHints()->startDragDistance())
        m_dragging = true;
    if (m_dragging && m_held)
        dragMark(event->position());
    else if (m_dragging)
        placeCursor(event->position(), true);
}

void ScoreView::dragMark(QPointF position)
{
    const Layout& pages = m_held->book.layout;
    const Score& score = m_controller->editor().score();
    // On the desk between the pages it stays where it was last.
    const auto from = toLayout(m_pressed);
    const auto to = toLayout(position);
    if (!from || !to)
        return;
    const Layout::Landing landing = pages.landing(score, m_held->mark, *from, *to);
    if (landing.to == m_held->landing.to && landing.lift == m_held->landing.lift)
        return;
    m_held->landing = landing;
    m_held->shown = m_held->mark.ref;
    m_held->shown.at = landing.to;
    const Score moved = withLift(withMarkMoved(score, m_held->mark.ref, landing.to), m_held->shown, landing.lift);
    m_controller->showDrag(QString::fromStdString(describeMark(moved, m_held->shown) + ", " + describeLift(landing.lift) + ", "
                                                  + moved.barName(landing.to.bar)));
    m_book = m_controller->paper().scoreBook(moved);
    update();
}

void ScoreView::endDrag()
{
    if (!m_held)
        return;
    m_book = m_held->book;
    m_held.reset();
    m_controller->showDrag({});
    m_dragging = false;
    update();
}

void ScoreView::mouseReleaseEvent(QMouseEvent*)
{
    if (!m_held)
        return;
    const MarkRef mark = m_held->mark.ref;
    const Layout::Landing landing = m_held->landing;
    endDrag();
    if (landing.to == mark.at && landing.lift == liftOf(m_controller->editor().score(), mark))
        return;
    Args args = markArgs(mark);
    args.set("toBar", std::to_string(landing.to.bar));
    args.set("toOffset", std::to_string(landing.to.offset.num()) + "/" + std::to_string(landing.to.offset.den()));
    args.set("lift", std::to_string(landing.lift));
    m_controller->perform("mark.place", args);
}

void ScoreView::mouseUngrabEvent()
{
    endDrag();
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

void ScoreView::paintNextNote(QPainter& painter, int page) const
{
    if (!m_pointer || !m_controller->writing() || m_controller->asking())
        return;
    const auto hit = hitAt(*m_pointer);
    if (!hit)
        return;
    const Moment at = writePlace(*hit);
    const NoteValue value = m_controller->editor().inputDuration.value;
    const double x = layout().xAt(at);
    const double top = layout().systems[size_t(layout().systemOf(at.bar))].staffTops[size_t(hit->staff)];
    if (pageAt(top) != page)
        return;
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
    // With Shift, or with a wheel or touchpad that can, from left to right.
    constexpr double pixelsPerStep = 60;
    QPointF by = QPointF(event->angleDelta()) / 120 * pixelsPerStep;
    if (event->modifiers().testFlag(Qt::ShiftModifier))
        by = by.transposed();
    scrollTo(m_scroll - by);
    updatePlayMarker();
}

} // namespace toccata
