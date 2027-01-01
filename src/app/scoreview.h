#pragma once
#include "app/controller.h"
#include "layout/layout.h"

#include <QQuickPaintedItem>
#include <QTimer>
#include <map>

namespace toccata {

// Shows the score's pages on a desk and receives the keyboard. The pages are those of the printed full
// score. Paints only what is visible, so memory use does not
// grow with the length of the score.
class ScoreView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(toccata::Controller* controller READ controller WRITE setController NOTIFY controllerChanged)
    Q_PROPERTY(QColor desk MEMBER m_desk NOTIFY colorsChanged)
    Q_PROPERTY(QColor edge MEMBER m_edge NOTIFY colorsChanged) // of the paper
    Q_PROPERTY(QColor paper MEMBER m_paper NOTIFY colorsChanged)
    Q_PROPERTY(QColor ink MEMBER m_ink NOTIFY colorsChanged)
    Q_PROPERTY(QColor editColor MEMBER m_editColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor writeColor MEMBER m_writeColor NOTIFY colorsChanged)
    Q_PROPERTY(QColor voice2Color MEMBER m_voice2Color NOTIFY colorsChanged)
    Q_PROPERTY(QColor voice3Color MEMBER m_voice3Color NOTIFY colorsChanged)
    Q_PROPERTY(QColor voice4Color MEMBER m_voice4Color NOTIFY colorsChanged)
    Q_PROPERTY(QColor warningColor MEMBER m_warningColor NOTIFY colorsChanged) // for notes out of range
    // The playback marker, in item coordinates.
    Q_PROPERTY(QRectF playMarker READ playMarker NOTIFY playMarkerChanged)
    // For scroll bars, in pixels.
    Q_PROPERTY(QPointF scroll READ scroll NOTIFY scrollChanged)
    Q_PROPERTY(QSizeF content READ content NOTIFY scrollChanged)
    // Where the cursor is in this item, to keep other things away from it.
    Q_PROPERTY(QRectF cursorArea READ cursorArea NOTIFY scrollChanged)

    // The text field for what is typed in the score: what it has to cover, in item coordinates, where
    // on the baseline the text stands, and how.
    Q_PROPERTY(QRectF typingArea READ typingArea NOTIFY scrollChanged)
    Q_PROPERTY(QPointF typingAt READ typingAt NOTIFY scrollChanged)
    Q_PROPERTY(double typingSize READ typingSize NOTIFY scrollChanged)
    Q_PROPERTY(bool typingBold READ typingBold NOTIFY scrollChanged)
    Q_PROPERTY(int typingAlign READ typingAlign NOTIFY scrollChanged) // 0 left, 1 centre, 2 right

public:
    explicit ScoreView(QQuickItem* parent = nullptr);

    Controller* controller() const { return m_controller; }
    void setController(Controller* controller);
    QRectF playMarker() const { return m_playMarker; }
    double space() const; // pixels between two staff lines
    // Where a point of the layout is in this item.
    QPointF toItem(Point p) const;
    const Layout& layout() const { return m_book.layout; }
    QPointF scroll() const { return m_scroll; }
    QSizeF content() const;
    QRectF cursorArea() const;
    QRectF typingArea() const;
    QPointF typingAt() const { return m_typing ? toItem(m_typing->at) : QPointF(); }
    double typingSize() const { return m_typing ? m_typing->size * space() : 0; }
    bool typingBold() const { return m_typing && m_typing->bold; }
    int typingAlign() const { return m_typing ? int(m_typing->align) : 0; }
    Q_INVOKABLE void scrollTo(QPointF corner);

    void paint(QPainter* painter) override;

Q_SIGNALS:
    void controllerChanged();
    void colorsChanged();
    void playMarkerChanged();
    void scrollChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseUngrabEvent() override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    void refresh();
    void moveTo(QPointF corner);
    void updateLayout();
    void updatePlayMarker();
    double pixelsPerMm() const;
    int pageAt(double y) const; // of the layout
    QRectF pageRect(int page) const; // the sheet, in this item
    // Where the page's music starts, in this item.
    QPointF pageStart(int page) const;
    std::optional<Point> toLayout(QPointF position) const;
    // Scrolls as little as possible to show a system, or if it is too tall one staff of it, and a
    // place from left to right.
    void showPlace(int system, int staff, double x);
    void paintSelection(QPainter& painter, int page) const;
    void paintCursor(QPainter& painter, int page) const;
    void paintNextNote(QPainter& painter, int page) const;
    std::optional<Layout::Hit> hitAt(QPointF position) const;
    // Where a click would write a note.
    Moment writePlace(const Layout::Hit& hit) const;
    void placeCursor(QPointF position, bool extend);
    // Shows the score as it will be if the marking is let go of here.
    void dragMark(QPointF position);
    void endDrag();
    void paintMark(QPainter& painter, int page) const;

    Controller* m_controller = nullptr;
    PrintScreen::Book m_book{};
    std::optional<Score> m_laidOut; // what the book shows, and how
    PrintScreen::Format m_format;
    QPointF m_scroll; // in pixels
    // Where the view was when the cursor last moved or the user scrolled. The bar at the bottom changes
    // height all the time; the view gives way to it, but comes back to this place.
    QPointF m_placed;
    struct Shown {
        int staff = -1;
        Moment cursor;
        std::optional<Score> score;
        double zoom = 0;
    } m_shown;
    int m_scoreId = 0;
    std::map<int, QPointF> m_others; // the same for the other open scores
    QRectF m_playMarker;
    QTimer m_playTimer;
    std::optional<QPointF> m_pointer; // while the mouse is in use over the score
    QPointF m_pressed;
    bool m_dragging = false;
    // A marking that is held with the mouse. Where it can go is measured on the pages as they were.
    struct Held {
        PlacedMark mark;
        PrintScreen::Book book;
        Layout::Landing landing;
        MarkRef shown;
    };
    std::optional<Held> m_held;
    std::optional<TextPlace> m_typing; // where the text that is typed stands
    int m_wheel = 0;
    QColor m_desk = Qt::lightGray;
    QColor m_edge = Qt::gray;
    QColor m_paper = Qt::white;
    QColor m_ink = Qt::black;
    QColor m_editColor;
    QColor m_voice2Color;
    QColor m_voice3Color;
    QColor m_voice4Color;
    QColor m_warningColor;
    QColor m_writeColor; // the cursor's shape differs too
};

} // namespace toccata
