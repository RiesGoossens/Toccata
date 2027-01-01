#include "app/scoreview.h"
#include "model/notation.h"
#include "window_helpers.h"

using namespace toccata;

namespace {

struct Mouse {
    App& app;
    ScoreView* view = app.window.window()->findChild<ScoreView*>();

    const PlacedMark& mark(MarkRef::Kind kind) const
    {
        const auto found = std::ranges::find_if(view->layout().marks, [&](const PlacedMark& m) { return m.ref.kind == kind; });
        REQUIRE(found != view->layout().marks.end());
        return *found;
    }
    QPoint at(Point p) const { return view->mapToScene(view->toItem(p)).toPoint(); }
    static Point middle(const PlacedMark& m) { return {(m.left + m.right) / 2, (m.top + m.bottom) / 2}; }
    void press(Point p) { QTest::mousePress(app.window.window(), Qt::LeftButton, {}, at(p)); }
    void move(Point p) { QTest::mouseMove(app.window.window(), at(p)); }
    void release(Point p) { QTest::mouseRelease(app.window.window(), Qt::LeftButton, {}, at(p)); }
};

} // namespace

TEST_CASE("Markings are dragged with the mouse and snap", "[marks]")
{
    QTemporaryDir folder;
    App app(folder);
    const Editor& editor = app.c().editor();
    app.keys.type("i5cdefgabcdefg");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Home, Qt::ControlModifier);
    app.keys.type(";6");
    Mouse mouse{app};
    REQUIRE(mouse.view);
    const PlacedMark start = mouse.mark(MarkRef::Dynamic);
    const Point grip = Mouse::middle(start);

    // A click chooses it.
    mouse.press(grip);
    mouse.release(grip);
    CHECK(editor.doc.mark == start.ref);
    CHECK_FALSE(editor.doc.selection);

    // To the third note, a little too low: it snaps.
    const double third = mouse.view->layout().slotAt(0, {0, {1, 2}})->x - start.x;
    mouse.press(grip);
    mouse.move({grip.x + third / 2, grip.y + 1});
    const Point there{grip.x + third + 0.3, grip.y + 0.5};
    mouse.move(there);
    CHECK(mouse.mark(MarkRef::Dynamic).ref.at == Moment{0, {1, 2}}); // it shows already
    CHECK(liftOf(editor.score(), start.ref) == 0);
    CHECK(markExists(editor.score(), start.ref)); // but is not written yet
    save(app.window.window(), "40-drag-snapped.png");
    mouse.release(there);
    MarkRef moved = start.ref;
    moved.at = {0, {1, 2}};
    CHECK(editor.doc.mark == moved);
    CHECK(liftOf(editor.score(), moved) == 0);

    // Far down, in steps, and one undo step takes it back.
    const Point now = Mouse::middle(mouse.mark(MarkRef::Dynamic));
    mouse.press(now);
    mouse.move({now.x, now.y + 1.5});
    mouse.move({now.x, now.y + 3.1});
    CHECK(app.c().positionText() == QStringLiteral("Dynamic f, 3 spaces below its standard height, bar 1"));
    save(app.window.window(), "41-drag-away.png");
    mouse.release({now.x, now.y + 3.1});
    CHECK(liftOf(editor.score(), moved) == -6);
    app.keys.press(Qt::Key_Z, Qt::ControlModifier);
    CHECK(liftOf(editor.score(), moved) == 0);
    CHECK(markExists(editor.score(), moved));

    // Esc while dragging leaves it where it was.
    mouse.press(now);
    mouse.move({now.x, now.y + 1.5});
    mouse.move({now.x, now.y + 4});
    CHECK(mouse.mark(MarkRef::Dynamic).y > now.y + 2);
    app.keys.press(Qt::Key_Escape);
    CHECK(mouse.mark(MarkRef::Dynamic).y < now.y + 2);
    mouse.release({now.x, now.y + 4});
    CHECK(liftOf(editor.score(), moved) == 0);

    // The keys work on what the mouse chose.
    app.keys.press(Qt::Key_Up);
    CHECK(liftOf(editor.score(), moved) == 1);
    app.keys.press(Qt::Key_Delete);
    CHECK_FALSE(markExists(editor.score(), moved));
}

TEST_CASE("Each kind of marking at its standard height", "[marks]")
{
    QTemporaryDir folder;
    App app(folder);
    app.keys.type("i5cdcb6cd5cbcd7c");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Home, Qt::ControlModifier);
    app.keys.type(";4;c");
    app.keys.press(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
    app.answer("Am . G . | F . C . | Am . G . | C");
    app.keys.press(Qt::Key_L, Qt::ControlModifier);
    app.answer("Mu-sic for the eve-ning light and day");
    app.keys.press(Qt::Key_Right, Qt::ControlModifier);
    app.keys.type(";6");
    app.keys.press(Qt::Key_Right, Qt::ControlModifier);
    app.keys.type(";r");
    save(app.window.window(), "42-standard-heights.png");
    const Layout& l = Mouse{app}.view->layout();
    for (MarkRef::Kind kind : {MarkRef::Dynamic, MarkRef::Hairpin, MarkRef::Chord, MarkRef::Lyric, MarkRef::Tempo, MarkRef::Rehearsal})
        CHECK(std::ranges::any_of(l.marks, [&](const PlacedMark& m) { return m.ref.kind == kind; }));
}

TEST_CASE("Texts and 8va lines are dragged like the other markings", "[marks]")
{
    QTemporaryDir folder;
    App app(folder);
    const Editor& editor = app.c().editor();
    app.keys.type("i5cdefgabc");
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Home, Qt::ControlModifier);
    app.keys.type(",t");
    app.answer("pizz.");
    app.keys.press(Qt::Key_Right, Qt::ControlModifier);
    app.keys.type(",8");
    Mouse mouse{app};
    const double step = mouse.view->layout().slotAt(0, {0, {1, 4}})->x - mouse.view->layout().slotAt(0, {0, 0})->x;

    const Point text = Mouse::middle(mouse.mark(MarkRef::Text));
    mouse.press(text);
    mouse.move({text.x + step / 2, text.y});
    mouse.move({text.x + step, text.y + 0.4});
    mouse.release({text.x + step, text.y + 0.4});
    CHECK(textAt(editor.score(), 0, {0, {1, 4}}) == "pizz.");
    REQUIRE(editor.doc.mark);
    CHECK(liftOf(editor.score(), *editor.doc.mark) == 0);

    const PlacedMark line = mouse.mark(MarkRef::Ottava);
    const Point grip{line.left + 1, (line.top + line.bottom) / 2};
    mouse.press(grip);
    mouse.move({grip.x, grip.y - 1});
    mouse.move({grip.x, grip.y - 2.1});
    mouse.release({grip.x, grip.y - 2.1});
    CHECK(liftOf(editor.score(), line.ref) == 4);
    app.keys.press(Qt::Key_Delete);
    CHECK(editor.score().octavesAt(0, {1, 0}) == 0);
}
