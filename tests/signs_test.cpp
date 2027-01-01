#include "helpers.h"
#include "layout/layout.h"
#include "model/edit.h"
#include "model/marks.h"
#include "model/notation.h"
#include "playback/sequence.h"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;
using Catch::Approx;

namespace {

struct Signs : Other {
    using Other::Other;
    const Score& score() const { return editor.score(); }
    const Event& event(int bar, size_t index) const { return score().bar(editor.doc.staff, bar).voices[0].events.at(index); }
    std::string message() const { return input.message(); }
    // Types in the score, letter by letter, as the text field does.
    void type(const std::string& text)
    {
        REQUIRE(input.typing());
        for (const char c : text)
            input.type(input.typing()->word() + c);
    }
    std::string word() const { return input.typing()->word(); }
};

std::vector<int> keysOf(const Sequence& q)
{
    std::vector<int> out;
    for (const PlayedNote& n : q.notes)
        out.push_back(n.key);
    return out;
}

} // namespace

TEST_CASE("Only one tremolo, arpeggio or breath at a note, and the same key again removes it")
{
    Signs s({"violin"}, 2);
    s.keys("I 5 C Shift+E D Esc Ctrl+Home , 1 , 3 , A , U , G , ,");
    CHECK(s.event(0, 0).articulations == unsigned(Tremolo3 | ArpeggioUp | Glissando | BreathMark));
    CHECK(s.message() == "Added a breath mark.");
    s.keys(", , , G , 3 , U");
    CHECK(s.event(0, 0).articulations == 0u);
    CHECK(s.message() == "Removed the arpeggio up.");
    // Signs that go together stay.
    s.keys(", D , H ; S");
    CHECK(s.event(0, 0).articulations == unsigned(DownBow | Harmonic | Staccato));
}

TEST_CASE("A sign that is not possible says why")
{
    Signs s({"violin"}, 1);
    s.keys("I 5 C Esc Ctrl+Home , A");
    CHECK(s.input.messageIsError());
    s.keys(", G");
    CHECK(s.message() == "A glissando needs a note after this one.");
    s.keys(", =");
    CHECK(s.input.messageIsError());
    CHECK(s.event(0, 0).articulations == 0u);
}

TEST_CASE("Accidentals on ornaments are heard and can go")
{
    Signs s({"violin"}, 1);
    s.keys("I 7 G Esc Ctrl+Home ; P");
    CHECK(keysOf(makeSequence(s.score())) == std::vector{67, 69, 67});
    s.keys(", -");
    CHECK(s.event(0, 0).ornamentAbove == -1);
    CHECK(keysOf(makeSequence(s.score())) == std::vector{67, 68, 67});
    s.keys(", - ; P ; O , ="); // a mordent goes below
    CHECK(s.event(0, 0).ornamentBelow == 1);
    CHECK(keysOf(makeSequence(s.score())) == std::vector{67, 66, 67});
    // A chosen ornament takes the accidental keys itself.
    s.keys("M");
    while (s.editor.doc.mark && s.editor.doc.mark->kind != MarkRef::Sign)
        s.keys("M");
    REQUIRE(s.editor.doc.mark);
    s.keys("0");
    CHECK(s.event(0, 0).ornamentBelow == 0);
    CHECK(s.event(0, 0).notes[0].pitch().name() == "G4");
}

TEST_CASE("Signs are heard in playback")
{
    Signs s({"violin"}, 2); // 100 to the minute: a quarter is 0.6 s
    SECTION("tremolo")
    {
        s.keys("I 5 C Esc Ctrl+Home , 2");
        const Sequence q = makeSequence(s.score());
        REQUIRE(q.notes.size() == 4);
        CHECK(q.notes[3].start == Approx(0.45));
        CHECK(q.notes[3].end == Approx(0.6));
    }
    SECTION("arpeggio")
    {
        s.keys("I 5 C Shift+E Shift+G Esc Ctrl+Home , N");
        const Sequence q = makeSequence(s.score());
        REQUIRE(q.notes.size() == 3);
        CHECK(q.notes[0].key > q.notes[2].key);
        CHECK(q.notes[0].start == Approx(0));
        CHECK(q.notes[2].start == Approx(0.1));
        CHECK(q.notes[2].end == Approx(0.6));
    }
    SECTION("glissando")
    {
        s.keys("I 5 C E Esc Ctrl+Home , G");
        CHECK(keysOf(makeSequence(s.score())) == std::vector{72, 73, 74, 75, 76});
    }
    SECTION("breath marks")
    {
        s.keys("I 5 C D Esc Ctrl+Home , , Right , /");
        const Sequence q = makeSequence(s.score());
        CHECK(q.notes[0].end == Approx(0.45));
        CHECK(q.notes[1].end == Approx(0.9));
    }
    SECTION("the pedal holds notes until it comes up, or until the same key")
    {
        s.keys("I 5 C D C E F Esc Ctrl+Home , P");
        const Sequence q = makeSequence(s.score());
        REQUIRE(q.notes.size() == 5);
        CHECK(q.notes[0].end == Approx(1.2));
        CHECK(q.notes[1].end == Approx(2.4));
        CHECK(q.notes[2].end == Approx(2.4));
        CHECK(q.notes[4].end == Approx(3.0));
    }
    SECTION("quintuplets")
    {
        s.keys("I 4 Ctrl+5 C D E F G");
        const Sequence q = makeSequence(s.score());
        REQUIRE(q.notes.size() == 5);
        CHECK(q.notes[1].start == Approx(0.24));
        CHECK(q.notes[4].end == Approx(1.2));
    }
}

TEST_CASE("An 8va line moves the notes on the page and not their sound")
{
    Signs s({"violin"}, 2);
    s.keys("I 5 C D E F G A B C Esc Ctrl+Home");
    const auto headOf = [&] {
        const Layout l = layoutScore(s.score(), 160);
        return l.slotAt(0, {0, 0})->x;
    };
    const double x = headOf();
    const std::vector<int> before = keysOf(makeSequence(s.score()));
    const std::string music = s.part(0);
    s.keys("Shift+Right Shift+Right , 8");
    CHECK(s.score().octavesAt(0, {0, {1, 4}}) == 1);
    CHECK(s.score().octavesAt(0, {0, {3, 4}}) == 0);
    CHECK(keysOf(makeSequence(s.score())) == before);
    CHECK(s.part(0) == music);
    CHECK(headOf() == Approx(x).margin(3));
    // The same again over the same notes removes it, and another kind takes its place.
    s.keys("Ctrl+Z Ctrl+Home , 9 , 5");
    CHECK(s.score().octavesAt(0, {0, 0}) == 2);
    s.keys(", 5");
    CHECK(s.score().bar(0, 0).marks.empty());
    CHECK(s.message() == "Removed the 15ma line.");
}

TEST_CASE("A pedal is for both staves of a piano")
{
    Signs s({"piano"}, 1);
    s.keys("I 5 C D E F Esc Ctrl+Home , P");
    CHECK(s.score().bar(0, 0).marks.empty());
    REQUIRE(s.score().bar(1, 0).marks.size() == 1);
    CHECK(s.score().bar(1, 0).marks[0].kind == Mark::Pedal);
    for (const PlayedNote& n : makeSequence(s.score()).notes)
        CHECK(n.end == Approx(2.4));
}

TEST_CASE("Lyrics are typed word by word")
{
    Signs s({"soprano"}, 2);
    s.keys("I 5 C D E F G Esc Ctrl+Home Ctrl+L");
    s.type("Ky-rie  e-");
    // Two spaces leave a note without a syllable.
    CHECK(s.input.typing()->mark().at == Moment{1, 0});
    CHECK(s.input.preview().bar(0, 0).voices[0].events[3].lyric == "e-");
    CHECK(s.event(0, 0).lyric.empty());
    s.type("le");
    REQUIRE(s.input.finishTyping());
    CHECK(s.event(0, 0).lyric == "Ky-");
    CHECK(s.event(0, 1).lyric == "rie");
    CHECK(s.event(0, 2).lyric.empty());
    CHECK(s.event(0, 3).lyric == "e-");
    CHECK(s.event(1, 0).lyric == "le");

    // Many words at once, as from the clipboard, and a syllable too many.
    s.keys("Ctrl+L");
    s.input.type("Glo-ri-a _ in ex-");
    REQUIRE(s.input.finishTyping());
    CHECK(s.event(0, 2).lyric == "a");
    CHECK(s.event(0, 3).lyric == "_");
    CHECK(s.event(1, 0).lyric == "in");
    CHECK(s.message().find("1 syllable had no note") != std::string::npos);

    // Emptying a word removes it, and leaves the others.
    s.keys("Ctrl+L");
    REQUIRE(s.input.moveTyping(1));
    CHECK(s.word() == "ri");
    s.input.type("");
    REQUIRE(s.input.finishTyping());
    CHECK(s.event(0, 1).lyric.empty());
    CHECK(s.event(0, 2).lyric == "a");
}

TEST_CASE("Verses stand below each other and keep apart")
{
    Signs s({"soprano"}, 1);
    s.keys("I 5 C D E F Esc Ctrl+Home Ctrl+L");
    s.type("one two");
    s.input.typeVerse(1);
    REQUIRE(s.input.typing());
    CHECK(s.input.typing()->verse() == 1);
    s.type("three four");
    REQUIRE(s.input.finishTyping());
    CHECK(s.event(0, 1).lyricOf(0) == "two");
    CHECK(s.event(0, 1).lyricOf(1) == "four");
    s.keys(", L");
    CHECK(s.word() == "three");
    s.input.cancelPrompt();
    const Layout l = layoutScore(s.score(), 160);
    const PlacedMark* first = l.placedMark({MarkRef::Lyric, 0, 0, {0, 0}, 0});
    const PlacedMark* second = l.placedMark({MarkRef::Lyric, 0, 0, {0, 0}, 1});
    REQUIRE((first && second));
    CHECK(second->top >= first->bottom - 0.5);
}

TEST_CASE("Chord symbols are typed by beat, and the ones not touched keep their height")
{
    Signs s({"clarinet"}, 2);
    s.editor.doc.score = *withChords(s.score(), 0, {0, 0}, "C . G | F");
    s.editor.doc.score = withLift(s.score(), {MarkRef::Chord, 0, 0, {0, {1, 2}}}, 5);
    s.keys("Ctrl+Shift+K");
    CHECK(s.word() == "D"); // as the clarinet reads it
    s.type(" ");
    s.type("E7 ");
    CHECK(s.word() == "A");
    REQUIRE(s.input.finishTyping());
    CHECK(chordAt(s.score(), 0, {0, {1, 4}}) == "D7");
    CHECK(chordAt(s.score(), 0, {0, {1, 2}}) == "G");
    CHECK(liftOf(s.score(), {MarkRef::Chord, 0, 0, {0, {1, 2}}}) == 5);
    CHECK(chordAt(s.score(), 0, {1, 0}) == "F");
    // What is not a chord stays open to correct.
    s.keys("Ctrl+Shift+K");
    s.input.type("?");
    CHECK_FALSE(s.input.finishTyping());
    CHECK(s.input.messageIsError());
    s.input.type("");
    REQUIRE(s.input.finishTyping());
    CHECK(chordAt(s.score(), 0, {0, 0}).empty());
}

TEST_CASE("Texts snap above the staff, for one instrument or everybody")
{
    Signs s({"violin", "viola"}, 3);
    s.keys("I 5 C D E F G A B C Esc Ctrl+Home Alt+Down , T");
    s.type("pizz.");
    REQUIRE(s.input.finishTyping());
    CHECK(textAt(s.score(), 1, {0, 0}) == "pizz.");
    s.keys("Ctrl+Right , E");
    s.type("With energy");
    REQUIRE(s.input.finishTyping());
    CHECK(s.score().barInfo[1].text == "With energy");
    const Layout l = layoutScore(s.score(), 160);
    CHECK(l.placedMark({MarkRef::Text, 1, 0, {0, 0}})->y < l.systems[0].staffTops[1]);
    CHECK(l.placedMark({MarkRef::BarText, 0, 0, {1, 0}})->y < l.systems[0].staffTops[0]);
    // Each part has the text for everybody.
    const Score part = partOf(s.score(), s.score().staves[1]->part);
    CHECK(part.barInfo[1].text == "With energy");
    // They are moved and removed like other markings.
    s.keys("M");
    REQUIRE(s.editor.doc.mark);
    CHECK(s.editor.doc.mark->kind == MarkRef::BarText);
    s.keys("Up Up");
    CHECK(s.score().barInfo[1].textLift == 2);
    s.keys("Delete");
    CHECK(s.score().barInfo[1].text.empty());
    CHECK(s.score().barInfo[1].textLift == 0);
}

TEST_CASE("Fingerings go to the notes one by one")
{
    Signs s({"piano"}, 1);
    s.keys("I 5 C Shift+E D E Esc Ctrl+Home , F");
    s.type("1+3 2 ");
    REQUIRE(s.input.finishTyping());
    CHECK(s.event(0, 0).fingering == "1+3");
    CHECK(s.event(0, 1).fingering == "2");
    s.keys(", F");
    s.input.type("9");
    CHECK_FALSE(s.input.finishTyping());
    CHECK(s.event(0, 0).fingering == "1+3");
    s.input.cancelPrompt();
    s.keys("; X");
    CHECK(s.event(0, 0).fingering.empty());
}

TEST_CASE("Quintuplets are made and undone")
{
    Signs s({"violin"}, 1);
    s.keys("I 5 C Esc Ctrl+Home Ctrl+5");
    CHECK(s.part(0) == "{5:C5/16 r/16 r/16 r/16 r/16} r/4 r/2");
    s.keys("Ctrl+3");
    CHECK(s.part(0) == "{C5/8 r/8 r/8} r/4 r/2");
    s.keys("Ctrl+3");
    CHECK(s.part(0) == "C5/4 r/4 r/2");
    CHECK(problemsIn(s.score()) == "");
}

TEST_CASE("Another command first writes what is being typed")
{
    Signs s({"violin"}, 1);
    s.keys("I 5 C Esc Ctrl+T");
    s.type("Song");
    s.input.run("cursor.bar", {{"by", "-1"}});
    CHECK(s.score().title == "Song");
    CHECK_FALSE(s.input.typing());
    s.keys("Ctrl+Z");
    CHECK(s.score().title.empty());
}
