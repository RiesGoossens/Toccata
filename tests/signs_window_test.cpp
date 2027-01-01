#include "app/scoreview.h"
#include "window_helpers.h"

using namespace toccata;

namespace {

QQuickItem* textField(App& app) { return app.window.window()->findChild<QQuickItem*>(QStringLiteral("scoreText")); }
std::string shown(App& app) { return textField(app)->property("text").toString().toStdString(); }
// Types as it stands, also the spaces.
void write(App& app, const char* text)
{
    for (; *text; ++text)
        QTest::keyClick(app.window.window(), *text);
}
void home(App& app)
{
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_Home, Qt::ControlModifier);
}

} // namespace

TEST_CASE("All new signs with the keys, and how they look", "[signs]")
{
    QTemporaryDir folder;
    App app(folder);
    const auto event = [&](int bar, size_t index) { return app.c().editor().score().bar(0, bar).voices[0].events.at(index); };
    const auto chord = [&] {
        app.keys.press(Qt::Key_E, Qt::ShiftModifier);
        app.keys.press(Qt::Key_G, Qt::ShiftModifier);
    };
    app.keys.type("i5c");
    chord();
    app.keys.type("dedcba7c");
    chord();
    app.keys.type("j5cdef gfed cdef 6ce");
    home(app);
    app.keys.type(",a,8");
    CHECK(event(0, 0).articulations == unsigned(Arpeggio));
    app.keys.press(Qt::Key_Right);
    app.keys.type(",1");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",2");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",3,,");
    CHECK(event(0, 3).articulations == unsigned(Tremolo3 | BreathMark));
    app.keys.press(Qt::Key_Right);
    app.keys.type(",d");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",v");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",h");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",s,/");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",u,3,p"); // up, and a tremolo under a pedal
    app.keys.press(Qt::Key_Right);
    app.keys.type(";w,=");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",g");
    app.keys.press(Qt::Key_Right);
    app.keys.type(";n,-");
    app.keys.press(Qt::Key_Right);
    app.keys.type(",z");
    save(app.window.window(), "50-signs.png");
    CHECK(app.c().editor().score().octavesAt(0, {0, {1, 2}}) == 1);

    app.keys.press(Qt::Key_Right, Qt::ControlModifier);
    app.keys.press(Qt::Key_5, Qt::ControlModifier); // a quintuplet in place of one note
    CHECK(event(4, 0).tupletNotes == 5);
    app.keys.press(Qt::Key_Z, Qt::ControlModifier);
    app.keys.type("i3");
    app.keys.press(Qt::Key_5, Qt::ControlModifier); // the same while writing
    app.keys.type("defga");
    CHECK(describeStaff(app.c().editor().score(), 0).find("{5:D4/16 E4/16 F4/16 G4/16 A4/16}") != std::string::npos);
    app.keys.press(Qt::Key_Escape);
    save(app.window.window(), "51-quintuplet.png");

    // A key for what cannot be done says why.
    home(app);
    app.keys.press(Qt::Key_Right);
    app.keys.type(",a");
    CHECK(app.c().message() == QStringLiteral("An arpeggio needs a chord."));
    app.keys.type(",=");
    CHECK(app.c().messageIsError());
    app.keys.type(",");
    QTest::qWait(400);
    save(app.window.window(), "52-next-keys.png");
    app.keys.press(Qt::Key_Escape);
}

TEST_CASE("Text is typed in the score itself", "[signs]")
{
    QTemporaryDir folder;
    App app(folder);
    const auto lyric = [&](int bar, size_t index, int verse = 0) { return app.c().editor().score().bar(0, bar).voices[0].events.at(index).lyricOf(verse); };
    app.keys.type("i5cdefgabc");
    home(app);

    app.keys.press(Qt::Key_L, Qt::ControlModifier);
    REQUIRE(app.c().typing());
    CHECK(front(app.window.window()) == app.window.window()); // no window of its own
    CHECK(textField(app)->hasActiveFocus());
    write(app, "Glo-ri-a");
    CHECK(shown(app) == "a");
    CHECK(app.c().editor().score().bar(0, 0).voices[0].events[0].lyric.empty()); // not yet
    CHECK(app.c().shownScore().bar(0, 0).voices[0].events[0].lyric == "Glo-");   // but it shows
    save(app.window.window(), "53-typing-lyrics.png");
    app.keys.press(Qt::Key_Down);
    CHECK(lyric(0, 1) == "ri-");
    CHECK(shown(app).empty());
    write(app, "sing now ");
    app.keys.enter();
    CHECK_FALSE(app.c().typing());
    CHECK(lyric(0, 0, 1) == "sing");
    CHECK(lyric(0, 1, 1) == "now");

    // Through what is there, correcting one word. The whole entry is one undo step.
    app.keys.press(Qt::Key_L, Qt::ControlModifier);
    CHECK(shown(app) == "Glo");
    write(app, " ");
    CHECK(shown(app) == "ri");
    write(app, " ");
    CHECK(shown(app) == "a");
    write(app, "ah o");
    app.keys.press(Qt::Key_Backspace);
    app.keys.press(Qt::Key_Backspace);
    CHECK(shown(app) == "ah"); // back at the word before
    write(app, "a");
    app.keys.enter();
    CHECK(lyric(0, 0) == "Glo-");
    CHECK(lyric(0, 1) == "ri-");
    CHECK(lyric(0, 2) == "aha");
    CHECK(lyric(0, 3).empty());
    app.keys.press(Qt::Key_Z, Qt::ControlModifier);
    CHECK(lyric(0, 2) == "a");

    // Esc changes nothing.
    app.keys.press(Qt::Key_L, Qt::ControlModifier);
    write(app, "No no no");
    app.keys.press(Qt::Key_Escape);
    CHECK_FALSE(app.c().typing());
    CHECK(lyric(0, 0) == "Glo-");
    CHECK(app.window.window()->findChild<ScoreView*>()->hasActiveFocus());

    // Chord symbols by beat; what makes no sense says so and stays.
    app.keys.press(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
    write(app, "Am  G | ?");
    app.keys.enter();
    CHECK(app.c().messageIsError());
    CHECK(app.c().typing());
    app.keys.press(Qt::Key_Backspace);
    write(app, "F7");
    save(app.window.window(), "54-typing-chords.png");
    app.keys.enter();
    const Score& score = app.c().editor().score();
    CHECK(score.bar(0, 0).marks.size() == 2);
    CHECK(score.bar(0, 1).marks.size() == 1);

    // Texts, fingerings, the tempo and the title.
    app.keys.type(",t");
    app.answer("pizz.");
    app.keys.press(Qt::Key_Right, Qt::ControlModifier);
    app.keys.type(",e");
    write(app, "With energy");
    save(app.window.window(), "55-typing-text-for-everybody.png");
    app.keys.enter();
    CHECK(score.barInfo[1].text == "With energy");
    home(app);
    app.keys.type(",f");
    app.answer("1 2 3 4");
    CHECK(score.bar(0, 0).voices[0].events[3].fingering == "4");
    app.keys.press(Qt::Key_M, Qt::ShiftModifier);
    app.answer("Allegro 132");
    CHECK(score.barInfo[0].tempoText == "Allegro");
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    write(app, "A new song");
    save(app.window.window(), "56-typing-title.png");
    app.keys.enter();
    CHECK(score.title == "A new song");
    app.keys.press(Qt::Key_T, Qt::ControlModifier | Qt::ShiftModifier);
    app.answer("A. Composer");
    CHECK(score.composer == "A. Composer");

    // Another command first keeps what is typed, and so does a click in the score.
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    write(app, "Better song");
    click(app.window.window(), QStringLiteral("Lyrics"));
    CHECK(score.title == "Better song");
    CHECK(app.c().typing());
    QTest::mouseClick(app.window.window(), Qt::LeftButton, {}, QPoint(600, 700));
    CHECK_FALSE(app.c().typing());
    app.keys.press(Qt::Key_T, Qt::ControlModifier);
    write(app, "Best song");
    app.keys.press(Qt::Key_Right, Qt::AltModifier); // does nothing, but not a part of the text either
    CHECK(score.title == "Best song");
    CHECK_FALSE(app.c().typing());
    home(app);
    save(app.window.window(), "57-texts.png");
}
