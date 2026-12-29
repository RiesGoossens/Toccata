#include "app/scoreview.h"
#include "window_helpers.h"

using namespace toccata;

TEST_CASE("A real score by keyboard alone, saved and opened again", "[real]")
{
    QTemporaryDir folder;
    const QString file = folder.filePath(QStringLiteral("Song.toccata"));
    std::vector<std::string> music;
    {
        AppOptions options;
        options.chooseFile = [&](bool) { return file; };
        App app(folder, false, options);
        QQuickWindow* window = app.window.window();
        const Editor& editor = app.c().editor();
        const Score& score = editor.score();

        // Violin and viola become soprano, clarinet and piano.
        app.keys.press(Qt::Key_I, Qt::ControlModifier);
        app.keys.type("sop");
        QTest::qWait(30);
        save(window, "20-add-instrument.png");
        app.keys.enter();
        for (const char* name : {"clar", "piano"}) {
            app.keys.press(Qt::Key_I, Qt::ControlModifier);
            app.answer(name);
        }
        app.keys.type("g");
        app.answer("violin");
        app.keys.press(Qt::Key_I, Qt::ControlModifier | Qt::ShiftModifier);
        app.keys.type("g");
        app.answer("viola");
        app.keys.press(Qt::Key_I, Qt::ControlModifier | Qt::ShiftModifier);
        REQUIRE(score.staffCount() == 4);
        CHECK(score.staffName(1) == "Clarinet in B\u266D");

        app.keys.type("g");
        app.answer("soprano");
        app.keys.press(Qt::Key_K, Qt::ShiftModifier);
        app.answer("F");
        app.keys.press(Qt::Key_M, Qt::ShiftModifier);
        app.answer("Andante 84");

        // Soprano: a triplet, a slur, lyrics.
        app.keys.type("i5fg");
        app.keys.press(Qt::Key_3, Qt::ControlModifier);
        app.keys.type("4sabca"); // the slur starts with the triplet
        app.keys.press(Qt::Key_3, Qt::ControlModifier);
        app.keys.type("5g");
        app.keys.type("s6ag7f");
        app.keys.type(";f");
        app.keys.press(Qt::Key_Escape);
        app.keys.type("bbb");
        CHECK(editor.currentMoment() == Moment{0, 0});
        app.keys.press(Qt::Key_L, Qt::ControlModifier);
        app.answer("Mu-sic for _ _ _ _ ev-'ry day");
        app.keys.type(";4;c");
        app.keys.type("w;6");
        app.keys.press(Qt::Key_K, Qt::ControlModifier | Qt::ShiftModifier);
        app.answer("Bb . C7 | Fmaj7 . F6");

        // Clarinet: articulations, a note out of range.
        app.keys.press(Qt::Key_Down, Qt::AltModifier);
        app.keys.type("bbi4g;sa;sb;sc;s5d;ae;m7d");
        app.keys.press(Qt::Key_Escape);
        app.keys.type("bb;3");

        // Piano: two voices in the right hand, a bass line.
        app.keys.press(Qt::Key_Down, Qt::AltModifier);
        app.keys.type("bbi5fgab6cd7c");
        app.keys.press(Qt::Key_2, Qt::AltModifier);
        CHECK(app.c().inputText().startsWith(QStringLiteral("Voice 2")));
        app.keys.press(Qt::Key_Escape);
        app.keys.type("g");
        app.answer("1");
        app.keys.type("i6cd4efgaefga");
        app.keys.press(Qt::Key_Escape);
        app.keys.type("bb;4");
        app.keys.press(Qt::Key_Down, Qt::AltModifier);
        app.keys.type("bbi6fcdc7f");
        app.keys.press(Qt::Key_Escape);

        app.keys.type("g");
        app.answer("3");
        app.keys.type(";r");
        app.keys.press(Qt::Key_M, Qt::ShiftModifier);
        app.answer("Allegro 132");
        CHECK(problemsIn(score) == "");
        CHECK(score.bar(2, 0).voices.size() == 2);
        CHECK(app.part(0).find("{(") != std::string::npos);
        CHECK(score.tempoAt(3) == 132);
        app.keys.type("g");
        app.answer("piano");
        app.keys.press(Qt::Key_2, Qt::AltModifier);
        save(window, "21-real-score.png");

        // The Markings menu shows what can follow.
        app.keys.type(";");
        QTest::qWait(30);
        CHECK(itemWithText(window->contentItem(), QStringLiteral("Staccato")));
        save(window, "22-markings.png");
        app.keys.press(Qt::Key_Escape);
        app.keys.type("g");
        app.answer("soprano");
        app.keys.press(Qt::Key_L, Qt::ControlModifier);
        QTest::qWait(30);
        save(window, "23-lyrics.png");
        app.keys.press(Qt::Key_Escape);

        app.keys.press(Qt::Key_C, Qt::ControlModifier | Qt::ShiftModifier);
        CHECK(score.concertPitch);
        save(window, "24-concert-pitch.png");
        for (int staff = 0; staff < score.staffCount(); ++staff)
            music.push_back(app.part(staff));
        app.keys.press(Qt::Key_S, Qt::ControlModifier);
        CHECK_FALSE(app.c().hasUnsavedChanges());
        CHECK(window->close());
    }
    App app(folder, true);
    app.keys.type("1");
    REQUIRE(app.c().page() == Controller::ScorePage);
    REQUIRE(app.c().editor().score().staffCount() == int(music.size()));
    for (int staff = 0; staff < int(music.size()); ++staff)
        CHECK(app.part(staff) == music[size_t(staff)]);
    CHECK(app.c().editor().score().concertPitch);
    CHECK(app.c().editor().score().tempoAt(3) == 132);
}

TEST_CASE("The mouse picks a voice and an instrument", "[real]")
{
    QTemporaryDir folder;
    App app(folder);
    QQuickWindow* window = app.window.window();
    app.keys.type("i5cccc");
    app.keys.press(Qt::Key_Escape);
    app.keys.type("bb");
    app.keys.press(Qt::Key_2, Qt::AltModifier);
    app.keys.type("i5cccc");
    for (int i = 0; i < 3; ++i)
        app.keys.type("j"); // the last one goes far below
    app.keys.press(Qt::Key_Escape);
    app.keys.press(Qt::Key_1, Qt::AltModifier);
    CHECK(app.c().editor().doc.voice == 0);

    const auto* view = window->findChild<ScoreView*>();
    REQUIRE(view);
    const Layout layout = layoutScore(app.c().editor().score(), view->width() / view->space());
    const Slot* low = layout.slotAt(0, {0, {3, 4}}, 1);
    REQUIRE(low);
    QTest::mouseClick(window, Qt::LeftButton, {},
                      view->mapToScene(view->toItem({low->x + 0.5, low->top + low->highest})).toPoint());
    CHECK(app.c().editor().doc.voice == 1);
    CHECK(app.c().editor().doc.cursor == Moment{0, {3, 4}});

    app.keys.press(Qt::Key_I, Qt::ControlModifier);
    app.keys.type("sax");
    QTest::qWait(50);
    save(window, "25-instruments.png");
    click(window, QStringLiteral("   Tenor Saxophone"));
    CHECK_FALSE(app.c().asking());
    CHECK(app.c().editor().score().staffCount() == 3);
    CHECK(app.c().editor().score().staffName(1) == "Tenor Saxophone");
    app.keys.type("i5c"); // the score has the keyboard
    CHECK(app.part(1).find("/4") != std::string::npos);

    click(window, QStringLiteral("Menu"));
    QTest::qWait(50);
    click(window, QStringLiteral("Concert pitch on or off\tCtrl+Shift+C"));
    CHECK(app.c().editor().score().concertPitch);
}
