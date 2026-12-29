#pragma once
#include "app/controller.h"

#include <QQmlApplicationEngine>
#include <QQuickWindow>

namespace toccata {

// The main window with everything behind it.
class Window {
public:
    explicit Window(AppOptions options);

    Controller& controller() { return m_controller; }
    QQmlEngine& engine() { return m_engine; }
    QQuickWindow* window() const { return m_window; }

private:
    Controller m_controller;
    QQmlApplicationEngine m_engine; // after the controller, because QML uses it until the end
    QQuickWindow* m_window = nullptr;
};

} // namespace toccata
