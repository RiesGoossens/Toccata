#include "app/window.h"

#include <QGuiApplication>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Toccata"));
    app.setApplicationVersion(QStringLiteral(TOCCATA_VERSION));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    toccata::AppOptions options;
    options.silent = qEnvironmentVariable("TOCCATA_AUDIO") == QLatin1String("null");
    options.dataFolder = qEnvironmentVariable("TOCCATA_DATA", QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    for (const QString& argument : app.arguments().mid(1)) {
        if (!argument.startsWith(QLatin1String("--")))
            options.file = argument;
    }
    toccata::Window window(options);

    // Used by the build to check that the packaged app has all its files.
    if (app.arguments().contains(QLatin1String("--smoke-test")))
        QTimer::singleShot(1000, &app, &QCoreApplication::quit);
    return app.exec();
}
