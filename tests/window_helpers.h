#pragma once
#include "app/window.h"
#include "helpers.h"

#include <QImage>
#include <QPixmap>
#include <QQuickItem>
#include <QScreen>
#include <QTemporaryDir>
#include <vector>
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

// The pop-up window that is open, or else the main window.
inline QQuickWindow* front(QQuickWindow* main)
{
    auto* window = main->property("front").value<QQuickWindow*>();
    return window ? window : main;
}

// Saves a picture if TOCCATA_SCREENSHOTS names a folder.
inline void save(QQuickWindow* window, const char* name)
{
    const QString folder = qEnvironmentVariable("TOCCATA_SCREENSHOTS");
    if (!folder.isEmpty())
        CHECK(front(window)->grabWindow().save(folder + u'/' + QLatin1String(name)));
}

// The same for all that is on the screen, with the frames that the system draws.
inline void saveScreen(QQuickWindow* window, const char* name)
{
    const QString folder = qEnvironmentVariable("TOCCATA_SCREENSHOTS");
    if (!folder.isEmpty())
        CHECK(window->screen()->grabWindow(0).save(folder + u'/' + QLatin1String(name)));
}

inline AppOptions testOptions(const QString& dataFolder, bool startScreen)
{
    AppOptions options;
    options.silent = true;
    options.startScreen = startScreen;
    options.dataFolder = dataFolder;
    return options;
}

// Finds a visible item by its text; those made by a Repeater are only children in the scene.
inline QQuickItem* itemWithText(QQuickItem* root, const QString& text)
{
    if (!root->isVisible())
        return nullptr;
    if (root->property("text").toString() == text)
        return root;
    const QList<QQuickItem*> children = root->childItems();
    for (auto it = children.rbegin(); it != children.rend(); ++it) { // what is on top first
        if (QQuickItem* found = itemWithText(*it, text))
            return found;
    }
    return nullptr;
}

inline void click(QQuickWindow* window, const QString& text)
{
    INFO(text.toStdString());
    QTest::qWait(30); // lists are laid out with the next frame
    window = front(window);
    QQuickItem* item = itemWithText(window->contentItem(), text);
    REQUIRE(item);
    QTest::mouseClick(window, Qt::LeftButton, {}, item->mapToScene({item->width() / 2, item->height() / 2}).toPoint());
}

// Opens the menus with the mouse, and chooses the last.
inline void chooseMenu(QQuickWindow* window, const std::vector<const char*>& path)
{
    for (const char* text : path) {
        QTest::qWait(60);
        click(window, QString::fromLatin1(text));
    }
    QTest::qWait(60);
}

struct App {
    explicit App(const QTemporaryDir& folder, bool startScreen = false, AppOptions options = {})
        : window([&] {
              options.silent = true;
              options.startScreen = startScreen;
              options.dataFolder = folder.path();
              return options;
          }())
        , keys(window.window())
    {
        REQUIRE(QTest::qWaitForWindowActive(window.window()));
    }
    const Controller& c() { return window.controller(); }
    // Types an answer to a question, spaces included.
    void answer(const char* text)
    {
        INFO(text);
        REQUIRE(c().asking());
        for (const char* t = text; *t; ++t)
            QTest::keyClick(window.window(), *t);
        keys.enter();
        CHECK_FALSE(c().asking());
    }
    std::string part(int staff = 0) { return describeStaff(c().editor().score(), staff); }

    Window window;
    Typist keys;
};

} // namespace toccata
