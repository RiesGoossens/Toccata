#include "app/window.h"

#include <QGuiApplication>
#include <QPrinterInfo>
#include <QQuickStyle>
#include <QStandardPaths>
#include <QTimer>

#ifdef Q_OS_WIN
#include <qt_windows.h>
#endif

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
#ifdef Q_OS_WIN
    // Tells the installer that the app is open; Windows removes it when the app ends. See installer/toccata.iss.
    CreateMutexW(nullptr, FALSE, L"ToccataIsOpen");
#endif
    app.setApplicationName(QStringLiteral("Toccata"));
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    toccata::AppOptions options;
    options.silent = qEnvironmentVariable("TOCCATA_AUDIO") == QLatin1String("null");
    options.dataFolder = qEnvironmentVariable("TOCCATA_DATA", QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    options.tellNews = true;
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
