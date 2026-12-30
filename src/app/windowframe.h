#pragma once
#include <QAbstractNativeEventFilter>
#include <QObject>
#include <QPointer>

class QQuickItem;
class QQuickWindow;

namespace toccata {

// Puts the menu bar inside the title bar on Windows. The window keeps its real frame, with its shadow,
// resizing, snapping and system menu, but the app draws the top of it, also the three buttons. Elsewhere
// the system's title bar stays.
class WindowFrame : public QObject, private QAbstractNativeEventFilter {
    Q_OBJECT
    Q_PROPERTY(bool custom READ custom NOTIFY changed)
    Q_PROPERTY(int inset READ inset NOTIFY changed)
    Q_PROPERTY(Part hovered READ hovered NOTIFY changed)
    Q_PROPERTY(Part pressed READ pressed NOTIFY changed)

public:
    enum Part { Nothing, Caption, Menu, Minimize, Maximize, Close, TopEdge, TopLeftCorner, TopRightCorner };
    Q_ENUM(Part)

    ~WindowFrame() override;

    // `pretend` draws the title bar on any system, for tests.
    void attach(QQuickWindow* window, bool pretend);

    bool custom() const { return m_custom; }
    // How much of the top is off the screen: Windows makes a maximized window a little larger than it.
    int inset() const { return m_inset; }
    Part hovered() const { return m_hovered; }
    Part pressed() const { return m_pressed; }

    // Told by the window: the title bar, the menu bar in it, and its buttons.
    Q_INVOKABLE void setItems(QQuickItem* bar, QQuickItem* menu, QQuickItem* minimize, QQuickItem* maximize, QQuickItem* close);
    // What a button does. Minimize, Maximize or Close.
    Q_INVOKABLE void press(toccata::WindowFrame::Part button);

    // What is at a point of the window, without its edges.
    Part partAt(QPointF point) const;

Q_SIGNALS:
    void changed();

private:
    bool nativeEventFilter(const QByteArray& type, void* message, qintptr* result) override;
    void set(Part& what, Part to);
    void measure();

    QPointer<QQuickWindow> m_window;
    QPointer<QQuickItem> m_bar, m_menu, m_minimize, m_maximize, m_close;
    void* m_handle = nullptr;
    bool m_custom = false;
    int m_inset = 0;
    Part m_hovered = Nothing;
    Part m_pressed = Nothing;
};

} // namespace toccata
