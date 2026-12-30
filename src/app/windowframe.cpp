#include "app/windowframe.h"

#include <QGuiApplication>
#include <QQuickItem>
#include <QQuickWindow>
#include <cmath>

#ifdef Q_OS_WIN
#include <qpa/qplatformwindow_p.h>
#include <windows.h>
#include <windowsx.h>
#endif

namespace toccata {

WindowFrame::~WindowFrame()
{
    if (m_handle)
        QCoreApplication::instance()->removeNativeEventFilter(this);
}

void WindowFrame::setItems(QQuickItem* bar, QQuickItem* menu, QQuickItem* minimize, QQuickItem* maximize, QQuickItem* close)
{
    m_bar = bar;
    m_menu = menu;
    m_minimize = minimize;
    m_maximize = maximize;
    m_close = close;
}

void WindowFrame::set(Part& what, Part to)
{
    if (what == to)
        return;
    what = to;
    Q_EMIT changed();
}

WindowFrame::Part WindowFrame::partAt(QPointF point) const
{
    const auto holds = [&](const QQuickItem* item) {
        return item && item->isVisible() && item->mapRectToScene(item->boundingRect()).contains(point);
    };
    if (!m_custom || !holds(m_bar))
        return Nothing;
    return holds(m_close) ? Close : holds(m_maximize) ? Maximize : holds(m_minimize) ? Minimize : holds(m_menu) ? Menu : Caption;
}

#ifdef Q_OS_WIN

namespace {

int topEdge(HWND window)
{
    const UINT dpi = GetDpiForWindow(window);
    return GetSystemMetricsForDpi(SM_CYSIZEFRAME, dpi) + GetSystemMetricsForDpi(SM_CXPADDEDBORDER, dpi);
}

constexpr LRESULT codes[] = {HTCLIENT, HTCAPTION, HTCLIENT, HTMINBUTTON, HTMAXBUTTON, HTCLOSE, HTTOP, HTTOPLEFT, HTTOPRIGHT};

} // namespace

void WindowFrame::attach(QQuickWindow* window, bool pretend)
{
    m_window = window;
    m_custom = pretend;
    window->create();
    using Native = QNativeInterface::Private::QWindowsWindow;
    if (auto* native = window->nativeInterface<Native>()) { // not on the test platform, which has no real windows
        const HWND handle = reinterpret_cast<HWND>(window->winId());
        m_handle = handle;
        m_custom = true;
        const int caption = topEdge(handle) + GetSystemMetricsForDpi(SM_CYCAPTION, GetDpiForWindow(handle));
        native->setCustomMargins({0, -caption, 0, 0});
        QCoreApplication::instance()->installNativeEventFilter(this);
        connect(window, &QWindow::visibilityChanged, this, &WindowFrame::measure);
        connect(window, &QWindow::screenChanged, this, &WindowFrame::measure);
    }
    Q_EMIT changed();
}

void WindowFrame::measure()
{
    const HWND handle = static_cast<HWND>(m_handle);
    const int inset = IsZoomed(handle) && m_window->visibility() != QWindow::FullScreen
        ? int(std::ceil(topEdge(handle) / m_window->devicePixelRatio())) : 0;
    if (inset != m_inset) {
        m_inset = inset;
        Q_EMIT changed();
    }
}

void WindowFrame::press(Part button)
{
    if (!m_handle) {
        if (button == Close && m_window)
            m_window->close();
        return;
    }
    const HWND handle = static_cast<HWND>(m_handle);
    const WPARAM command = button == Close ? SC_CLOSE : button == Minimize ? SC_MINIMIZE : IsZoomed(handle) ? SC_RESTORE : SC_MAXIMIZE;
    PostMessageW(handle, WM_SYSCOMMAND, command, 0);
}

bool WindowFrame::nativeEventFilter(const QByteArray&, void* message, qintptr* result)
{
    const MSG& msg = *static_cast<const MSG*>(message);
    if (msg.hwnd != m_handle || !m_window)
        return false;
    const auto buttonOf = [](WPARAM code) {
        return code == HTMINBUTTON ? Minimize : code == HTMAXBUTTON ? Maximize : code == HTCLOSE ? Close : Nothing;
    };
    switch (msg.message) {
    case WM_NCHITTEST: {
        POINT at{GET_X_LPARAM(msg.lParam), GET_Y_LPARAM(msg.lParam)};
        RECT inside;
        ScreenToClient(msg.hwnd, &at);
        GetClientRect(msg.hwnd, &inside);
        if (!PtInRect(&inside, at))
            return false; // the other three edges are the system's
        Part part = partAt(QPointF(at.x, at.y) / m_window->devicePixelRatio());
        // The top edge has no frame of its own, so it lies over the title bar.
        const int edge = topEdge(msg.hwnd);
        if (at.y < edge / 2 && !IsZoomed(msg.hwnd) && m_window->visibility() != QWindow::FullScreen && part != Close)
            part = at.x < edge ? TopLeftCorner : at.x >= inside.right - edge ? TopRightCorner : TopEdge;
        if (result)
            *result = codes[part];
        return true;
    }
    case WM_NCMOUSEMOVE: {
        set(m_hovered, buttonOf(msg.wParam));
        TRACKMOUSEEVENT leave{sizeof(TRACKMOUSEEVENT), TME_LEAVE | TME_NONCLIENT, msg.hwnd, 0};
        TrackMouseEvent(&leave);
        return false;
    }
    case WM_NCMOUSELEAVE:
    case WM_MOUSEMOVE:
        set(m_hovered, Nothing);
        set(m_pressed, Nothing);
        return false;
    case WM_NCLBUTTONDOWN:
    case WM_NCLBUTTONDBLCLK:
        set(m_pressed, buttonOf(msg.wParam));
        if (m_pressed == Nothing)
            return false;
        if (result) // messages from the queue have no answer
            *result = 0;
        return true; // or Windows would draw its own old buttons
    case WM_NCLBUTTONUP: {
        const Part released = buttonOf(msg.wParam);
        const Part before = m_pressed;
        set(m_pressed, Nothing);
        if (released == Nothing)
            return false;
        if (released == before) {
            set(m_hovered, Nothing);
            press(released);
        }
        if (result)
            *result = 0;
        return true;
    }
    case WM_SIZE:
        measure();
        return false;
    default:
        return false;
    }
}

#else

void WindowFrame::attach(QQuickWindow* window, bool pretend)
{
    m_window = window;
    m_custom = pretend;
    Q_EMIT changed();
}

void WindowFrame::measure() {}

void WindowFrame::press(Part button)
{
    if (!m_window)
        return;
    if (button == Close)
        m_window->close();
    else if (button == Minimize)
        m_window->showMinimized();
    else if (m_window->visibility() == QWindow::Maximized)
        m_window->showNormal();
    else
        m_window->showMaximized();
}

bool WindowFrame::nativeEventFilter(const QByteArray&, void*, qintptr*) { return false; }

#endif

} // namespace toccata
