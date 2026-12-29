#include "app/window.h"

#include <QGuiApplication>
#include <QQuickStyle>
#include <QTimer>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Toccata"));
    app.setApplicationVersion(QStringLiteral(TOCCATA_VERSION));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    toccata::Window window(qEnvironmentVariable("TOCCATA_AUDIO") == QLatin1String("null"));

    // Used by the build to check that the packaged app has all its files.
    if (app.arguments().contains(QLatin1String("--smoke-test")))
        QTimer::singleShot(1000, &app, &QCoreApplication::quit);
    return app.exec();
}
