#include "window_helpers.h"

using namespace toccata;

TEST_CASE("Repeats, clefs and grace notes in the window", "[tabs]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    app.answer("Etude");
    app.keys.type("i4defg5a4fg6a 5bagf 5defg 6af 5gfed 7d");
    app.keys.press(Qt::Key_Escape);
    // A pickup bar with two eighth notes.
    app.keys.type("/p");
    app.answer("1");
    app.keys.type("i4ga");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("w/["); // the repeat starts after it
    app.keys.type("w;g");
    app.answer("D E");
    app.keys.type("l;wl;nw/1");
    app.keys.type(";g");
    app.answer("F#");
    app.keys.type("w/2/s ;p l;o w/bll/t w/u/fw/c w/o");
    QTest::qWait(100);
    save(window, "50-notation.png");
    CHECK(problemsIn(app.c().editor().score()) == "");
}
