#include "app/window.h"

#include "app/scoreview.h"
#include "render/painter.h"

namespace toccata {

Window::Window(AppOptions options) : m_controller(std::move(options))
{
    loadMusicFont();
    qmlRegisterType<ScoreView>("Toccata", 1, 0, "ScoreView");
    qmlRegisterUncreatableType<Controller>("Toccata", 1, 0, "Controller", QStringLiteral("Provided by the app"));
    m_engine.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&m_controller)}});
    m_engine.load(QUrl(QStringLiteral("qrc:/src/app/qml/Main.qml")));
    if (m_engine.rootObjects().isEmpty())
        qFatal("The window could not be loaded.");
    m_window = qobject_cast<QQuickWindow*>(m_engine.rootObjects().constFirst());
}

} // namespace toccata
