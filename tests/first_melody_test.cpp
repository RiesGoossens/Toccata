// The first milestone from start to finish: the real window, real key events, no mouse.
#include "app/window.h"

#include <QGuiApplication>
#include <QImage>
#include <QQuickStyle>
#include <QTest>
#include <catch2/catch_session.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;

namespace {

class Typist {
public:
    explicit Typist(QQuickWindow* window) : m_window(window) {}

    // Letters, digits and symbols as typed on a keyboard; spaces only separate.
    void type(const QString& text)
    {
        for (QChar c : text) {
            if (c == u' ')
                continue;
            QTest::keyClick(m_window, c.toLatin1());
        }
    }
    void press(Qt::Key key, Qt::KeyboardModifiers mods = {}) { QTest::keyClick(m_window, key, mods); }

private:
    QQuickWindow* m_window;
};

void save(QQuickWindow* window, const char* name)
{
    const QString folder = qEnvironmentVariable("TOCCATA_SCREENSHOTS");
    if (!folder.isEmpty())
        CHECK(window->grabWindow().save(folder + u'/' + QLatin1String(name)));
}

} // namespace

TEST_CASE("Write, repeat, send, transpose and play by keyboard alone")
{
    Window app(true);
    QQuickWindow* window = app.window();
    REQUIRE(window);
    window->requestActivate();
    REQUIRE(QTest::qWaitForWindowActive(window));

    const Controller& controller = app.controller();
    const auto violinPart = [&] { return describeStaff(controller.editor().score(), 0); };
    const auto violaPart = [&] { return describeStaff(controller.editor().score(), 1); };
    const std::string emptyBars = "- | - | - | - | - | - | - | -";
    REQUIRE(violinPart() == emptyBars);
    REQUIRE(violaPart() == emptyBars);

    Typist keys(window);
    keys.type("i");
    keys.type("5cdef 6gg 5aaaa 7g 5ffff 6ee 5dddd 7c");
    save(window, "1-write.png");
    keys.press(Qt::Key_Escape);

    const std::string melody =
        "C5/4 D5/4 E5/4 F5/4 | G5/2 G5/2 | A5/4 A5/4 A5/4 A5/4 | G5/1 | "
        "F5/4 F5/4 F5/4 F5/4 | E5/2 E5/2 | D5/4 D5/4 D5/4 D5/4 | C5/1";
    CHECK(violinPart() == melody);

    keys.type("g1");
    keys.press(Qt::Key_Return);
    CHECK(controller.editor().doc.cursor == Moment{0, 0});

    keys.type("r8m");
    CHECK(violinPart() == melody + " | " + melody);

    keys.type("s8m");
    keys.type("vio");
    save(window, "2-send.png");
    keys.press(Qt::Key_Return);
    CHECK(violaPart() == melody + " | " + emptyBars);
    CHECK(controller.editor().doc.selection == Range{1, {0, 0}, {8, 0}});

    keys.type("t-8");
    keys.press(Qt::Key_Return);
    const std::string octaveLower =
        "C4/4 D4/4 E4/4 F4/4 | G4/2 G4/2 | A4/4 A4/4 A4/4 A4/4 | G4/1 | "
        "F4/4 F4/4 F4/4 F4/4 | E4/2 E4/2 | D4/4 D4/4 D4/4 D4/4 | C4/1";
    CHECK(violaPart() == octaveLower + " | " + emptyBars);
    CHECK(violinPart() == melody + " | " + melody);
    save(window, "3-result.png");

    CHECK_FALSE(controller.playing());
    keys.press(Qt::Key_Space);
    CHECK(controller.playing());
    CHECK(QTest::qWaitFor([&] { return controller.playPosition() > Moment{0, {1, 8}}; }, 5000));
    save(window, "4-playing.png");
    keys.press(Qt::Key_Space);
    CHECK_FALSE(controller.playing());

    int steps = 0;
    while (controller.editor().canUndo() && steps < 100) {
        keys.press(Qt::Key_Z, Qt::ControlModifier);
        ++steps;
    }
    CHECK(steps == 22 + 3); // every note, then repeat, send and transpose
    CHECK(violinPart() == emptyBars);
    CHECK(violaPart() == emptyBars);
    for (int i = 0; i < steps; ++i)
        keys.press(Qt::Key_Y, Qt::ControlModifier);
    CHECK(violinPart() == melody + " | " + melody);
    CHECK(violaPart() == octaveLower + " | " + emptyBars);
}

TEST_CASE("Questions can be cancelled and corrected from the keyboard")
{
    Window app(true);
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    Typist keys(app.window());
    const Editor& editor = app.controller().editor();

    keys.type("g99");
    keys.press(Qt::Key_Return);
    CHECK(app.controller().asking());
    CHECK(app.controller().messageIsError());
    keys.press(Qt::Key_Backspace);
    keys.press(Qt::Key_Backspace);
    keys.type("3");
    keys.press(Qt::Key_Return);
    CHECK_FALSE(app.controller().asking());
    CHECK(editor.doc.cursor == Moment{2, 0});

    keys.type("g");
    keys.press(Qt::Key_Escape);
    CHECK_FALSE(app.controller().asking());
    keys.type("i5c"); // the score has the keyboard again
    CHECK(describeStaff(editor.score(), 0).starts_with("- | - | C5/4"));
}

TEST_CASE("Denser notation can be typed and painted")
{
    Window app(true);
    REQUIRE(QTest::qWaitForWindowActive(app.window()));
    Typist keys(app.window());
    keys.type("i4cd3efga4b=c-de5.f4g3a4b3a5rcj6.c");
    for (Qt::Key key : {Qt::Key_D, Qt::Key_E, Qt::Key_G})
        keys.press(key, Qt::ShiftModifier);
    keys.type("6=f5g4a3b2cd4rr3rc.d2e");
    const QImage image = app.window()->grabWindow();
    CHECK_FALSE(image.isNull());
    save(app.window(), "5-dense.png");
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));
    return Catch::Session().run(argc, argv);
}
