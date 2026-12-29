#pragma once
#include "app/window.h"

#include <QImage>
#include <QTemporaryDir>
#include <QTest>
#include <catch2/catch_test_macros.hpp>

namespace toccata {

class Typist {
public:
    explicit Typist(QQuickWindow* window) : m_window(window) {}

    // Letters, digits and symbols as typed on a keyboard; spaces only separate.
    void type(const QString& text)
    {
        for (QChar c : text) {
            if (c != u' ')
                QTest::keyClick(m_window, c.toLatin1());
        }
    }
    void press(Qt::Key key, Qt::KeyboardModifiers mods = {}) { QTest::keyClick(m_window, key, mods); }
    void enter(int times = 1)
    {
        while (times-- > 0)
            press(Qt::Key_Return);
    }

private:
    QQuickWindow* m_window;
};

// Saves a picture if TOCCATA_SCREENSHOTS names a folder.
inline void save(QQuickWindow* window, const char* name)
{
    const QString folder = qEnvironmentVariable("TOCCATA_SCREENSHOTS");
    if (!folder.isEmpty())
        CHECK(window->grabWindow().save(folder + u'/' + QLatin1String(name)));
}

inline AppOptions testOptions(const QString& dataFolder, bool startScreen)
{
    AppOptions options;
    options.silent = true;
    options.startScreen = startScreen;
    options.dataFolder = dataFolder;
    return options;
}

} // namespace toccata
