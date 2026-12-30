#include "app/window.h"

#include <QGuiApplication>
#include <QPrinterInfo>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("Toccata"));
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
    if (app.arguments().contains(QLatin1String("--smoke-test"))) {
        constexpr int noPrinter = 4; // fine only if the computer has none
        QTimer::singleShot(1000, &app, [] { QCoreApplication::exit(QPrinterInfo::availablePrinterNames().isEmpty() ? noPrinter : 0); });
    }
    return app.exec();
}
