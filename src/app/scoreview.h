#pragma once
#include "app/controller.h"
#include "layout/layout.h"

#include <QQuickPaintedItem>
#include <QTimer>

namespace toccata {

// Shows the score and receives the keyboard. Paints only what is visible, so memory use does not
// grow with the length of the score.
class ScoreView : public QQuickPaintedItem {
    Q_OBJECT
    Q_PROPERTY(toccata::Controller* controller READ controller WRITE setController NOTIFY controllerChanged)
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

public:
    explicit ScoreView(QQuickItem* parent = nullptr);

    Controller* controller() const { return m_controller; }
    void setController(Controller* controller);
    QRectF playMarker() const { return m_playMarker; }
    double space() const; // pixels between two staff lines
    // Where a point of the layout is in this item.
    QPointF toItem(Point p) const { return {p.x * space(), (p.y - m_scroll) * space()}; }

    void paint(QPainter* painter) override;

Q_SIGNALS:
    void controllerChanged();
    void colorsChanged();
    void playMarkerChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void hoverMoveEvent(QHoverEvent* event) override;
    void hoverLeaveEvent(QHoverEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void geometryChange(const QRectF& now, const QRectF& before) override;

private:
    void refresh();
    void updateLayout();
    void updatePlayMarker();
    void showSystem(int system);
    void scrollTo(double top);
    void paintSelection(QPainter& painter) const;
    void paintCursor(QPainter& painter) const;
    void paintNextNote(QPainter& painter) const;
    std::optional<Layout::Hit> hitAt(QPointF position) const;
    // Where a click would write a note.
    Moment writePlace(const Layout::Hit& hit) const;
    void placeCursor(QPointF position, bool extend);

    Controller* m_controller = nullptr;
    Layout m_layout;
    double m_scroll = 0; // in staff spaces
    QRectF m_playMarker;
    QTimer m_playTimer;
    std::optional<QPointF> m_pointer; // while the mouse is in use over the score
    QPointF m_pressed;
    bool m_dragging = false;
    int m_wheel = 0;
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
