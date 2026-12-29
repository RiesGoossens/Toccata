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
    // The playback marker, in item coordinates.
    Q_PROPERTY(QRectF playMarker READ playMarker NOTIFY playMarkerChanged)

public:
    explicit ScoreView(QQuickItem* parent = nullptr);

    Controller* controller() const { return m_controller; }
    void setController(Controller* controller);
    QRectF playMarker() const { return m_playMarker; }

    void paint(QPainter* painter) override;

Q_SIGNALS:
    void controllerChanged();
    void playMarkerChanged();

protected:
    void keyPressEvent(QKeyEvent* event) override;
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

    Controller* m_controller = nullptr;
    Layout m_layout;
    double m_scroll = 0; // in staff spaces
    QRectF m_playMarker;
    QTimer m_playTimer;
};

} // namespace toccata
