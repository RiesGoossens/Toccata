#include "app/window.h"

#include "app/musicsymbol.h"
#include "app/printscreen.h"
#include "app/scoreview.h"
#include "app/toolicon.h"
#include "render/painter.h"

#include <QIcon>

namespace toccata {

Window::Window(AppOptions options) : m_controller(options)
{
    QCoreApplication::setApplicationVersion(QStringLiteral(TOCCATA_VERSION));
    loadScoreFonts();
    QGuiApplication::setWindowIcon(QIcon(QStringLiteral(":/resources/logo/toccata.png")));
    qmlRegisterType<ScoreView>("Toccata", 1, 0, "ScoreView");
    qmlRegisterUncreatableType<Controller>("Toccata", 1, 0, "Controller", QStringLiteral("Provided by the app"));
    qmlRegisterType<MusicSymbol>("Toccata", 1, 0, "MusicSymbol");
    qmlRegisterUncreatableType<KeyScreen>("Toccata", 1, 0, "KeyScreen", QStringLiteral("Provided by the app"));
    qmlRegisterUncreatableType<PrintScreen>("Toccata", 1, 0, "PrintScreen", QStringLiteral("Provided by the app"));
    qmlRegisterType<ToolIcon>("Toccata", 1, 0, "ToolIcon");
    qmlRegisterType<PagePreview>("Toccata", 1, 0, "PagePreview");
    qmlRegisterUncreatableType<Appearance>("Toccata", 1, 0, "Appearance", QStringLiteral("Provided by the app"));
    qmlRegisterUncreatableType<WindowFrame>("Toccata", 1, 0, "WindowFrame", QStringLiteral("Provided by the app"));
    qmlRegisterSingletonType(QUrl(QStringLiteral("qrc:/src/app/theme/Theme.qml")), "Toccata", 1, 0, "Theme");
    m_engine.setInitialProperties({{QStringLiteral("app"), QVariant::fromValue(&m_controller)}, {QStringLiteral("frame"), QVariant::fromValue(&m_frame)}});
    m_engine.load(QUrl(QStringLiteral("qrc:/src/app/qml/Main.qml")));
    if (m_engine.rootObjects().isEmpty())
        qFatal("The window could not be loaded.");
    m_window = qobject_cast<QQuickWindow*>(m_engine.rootObjects().constFirst());
    m_controller.addWindow(m_window);
    m_frame.attach(m_window, options.ownTitleBar); // before it shows, so that it does not change size
    m_window->show();
    m_controller.begin();
}

} // namespace toccata
