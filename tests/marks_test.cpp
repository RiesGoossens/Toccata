#include "files/scorefile.h"
#include "helpers.h"
#include "layout/layout.h"
#include "model/edit.h"
#include "model/marks.h"
#include "model/notation.h"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;

namespace {

// The heights of all markings of a kind, from the top line of their staff.
std::vector<double> heights(const Layout& l, MarkRef::Kind kind)
{
    std::vector<double> out;
    for (const PlacedMark& m : l.marks) {
        if (m.ref.kind == kind)
            out.push_back(m.y - l.systems[size_t(m.system)].staffTops[size_t(m.ref.staff)]);
    }
    return out;
}

const PlacedMark& placed(const Layout& l, const MarkRef& ref)
{
    const auto found = std::ranges::find(l.marks, ref, &PlacedMark::ref);
    REQUIRE(found != l.marks.end());
    return *found;
}

const MarkRef forte{MarkRef::Dynamic, 0, 0, {0, 0}};

} // namespace

TEST_CASE("Markings have the same height on every line of music")
{
    Session s;
    s.keys("I 5 C C C C D D D D E E E E F F F F G G G G A A A A B B B B C C C C Esc Ctrl+Home");
    for (int bar = 0; bar < 8; ++bar) {
        s.keys(bar % 2 ? "; 6" : "; 3");
        s.keys("Ctrl+Right");
    }
    s.editor.doc.score = *withChords(s.editor.score(), 0, {0, 0}, "Am | | Dm7 | | G7");
    s.editor.doc.score = withHairpin(s.editor.score(), 0, {3, {1, 2}}, {5, 0}, Mark::Crescendo);
    const Layout l = layoutPages(s.editor.score(), {70, 300});
    REQUIRE(l.systems.size() > 2);
    REQUIRE(heights(l, MarkRef::Dynamic).size() == 8);
    for (double y : heights(l, MarkRef::Dynamic))
        CHECK(y == Catch::Approx(7.5));
    REQUIRE(heights(l, MarkRef::Chord).size() == 3);
    for (double y : heights(l, MarkRef::Chord))
        CHECK(y == Catch::Approx(-3.1));
    for (double y : heights(l, MarkRef::Hairpin))
        CHECK(y == Catch::Approx(6.9));
}

TEST_CASE("A tempo goes over an ending only where they meet")
{
    Session s;
    Score score = s.editor.score();
    const auto tempoHeight = [](const Score& of) { return heights(layoutScore(of, 300), MarkRef::Tempo).front(); };
    const double standard = tempoHeight(score);
    score.barInfo[5].endings = 1;
    score.barInfo[5].repeatEnd = 2;
    score.barInfo[6].signs = Segno;
    CHECK(tempoHeight(score) == Catch::Approx(standard));
    score.barInfo[0].endings = 1;
    CHECK(tempoHeight(score) < standard - 1);
}

TEST_CASE("Only a note in the way moves the markings of its line out, all together")
{
    Session s;
    s.keys("I 5 C C C C C C C C C C C C C C C C Esc Ctrl+Home ; 6 Ctrl+Right ; 3");
    const auto low = [&](Moment at) {
        return writeEvent(s.editor.score(), 0, 0, at, {1, 4}, {{*Pitch::fromName("G3")}});
    };
    // Low, but not where a dynamic is.
    for (double y : heights(layoutScore(low({0, {1, 2}}), 200), MarkRef::Dynamic))
        CHECK(y == Catch::Approx(7.5));
    const std::vector<double> out = heights(layoutScore(low({1, 0}), 200), MarkRef::Dynamic);
    REQUIRE(out.size() == 2);
    CHECK(out[0] > 8.5);
    CHECK(out[0] == Catch::Approx(out[1]));
}

TEST_CASE("Lyrics stay at one height, under the dynamics if a staff has those")
{
    Session s;
    s.keys("I 5 C C C C C C C C Esc Ctrl+Home");
    s.editor.doc.score = withLyrics(s.editor.score(), 0, 0, {0, 0}, {"la", "la", "la", "la", "la", "la", "la", "la"}).score;
    const double alone = heights(layoutScore(s.editor.score(), 200), MarkRef::Lyric).front();
    CHECK(alone == Catch::Approx(7.4));
    s.keys("; 6");
    const Layout l = layoutScore(s.editor.score(), 200);
    REQUIRE(heights(l, MarkRef::Lyric).size() == 8);
    for (double y : heights(l, MarkRef::Lyric))
        CHECK(y == Catch::Approx(10.1));
}

TEST_CASE("A chosen marking moves with the arrows, and goes back")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6 M");
    // The tempo of bar 1 comes first.
    REQUIRE(s.editor.doc.mark);
    CHECK(s.editor.doc.mark->kind == MarkRef::Tempo);
    s.keys("M");
    REQUIRE(s.editor.doc.mark == forte);
    CHECK(s.editor.describePosition().starts_with("Dynamic f, at its standard height"));
    const std::string notes = s.violinPart();
    const double before = placed(layoutScore(s.editor.score(), 150), forte).y;
    s.keys("Down Down Down");
    CHECK(liftOf(s.editor.score(), forte) == -3);
    CHECK(placed(layoutScore(s.editor.score(), 150), forte).y == Catch::Approx(before + 1.5));
    CHECK(s.input.message() == "Dynamic f, 1.5 spaces below its standard height.");
    s.keys("Ctrl+Up");
    CHECK(liftOf(s.editor.score(), forte) == 1);
    s.keys("Right");
    MarkRef moved = forte;
    moved.at = {0, {1, 4}};
    CHECK(s.editor.doc.mark == moved);
    CHECK(s.editor.doc.cursor == moved.at);
    CHECK(liftOf(s.editor.score(), moved) == 1);
    CHECK_FALSE(markExists(s.editor.score(), forte));
    s.keys("; B");
    CHECK(liftOf(s.editor.score(), moved) == 0);
    s.keys("Ctrl+Z");
    CHECK(liftOf(s.editor.score(), moved) == 1);
    CHECK(s.editor.doc.mark == moved);
    CHECK(s.violinPart() == notes); // the arrows did not touch the notes
    s.keys("Delete");
    CHECK(marksIn(s.editor.score(), {0, {0, 0}, {8, 0}}).size() == 1);
    CHECK_FALSE(s.editor.doc.mark);
    s.keys("Right Left Left Up"); // and now they do
    CHECK(s.violinPart() != notes);
}

TEST_CASE("Esc and everything else lets go of a marking")
{
    for (const char* keys : {"Esc", "Ctrl+Right", "V", "I", "; S", "Shift+Right"}) {
        INFO(keys);
        Session s;
        s.keys("I 5 C D E F Esc Ctrl+Home ; 6 M");
        REQUIRE(s.editor.doc.mark);
        s.keys(keys);
        CHECK_FALSE(s.editor.doc.mark);
    }
}

TEST_CASE("A marking on an empty bar can be moved too")
{
    Session s;
    s.keys("Ctrl+Right ; 6 M Up");
    CHECK(liftOf(s.editor.score(), {MarkRef::Dynamic, 0, 0, {1, 0}}) == 1);
}

TEST_CASE("Putting back works on a whole selection")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6 ; A M M Up Up");
    const MarkRef accent{MarkRef::Sign, 0, 0, {0, 0}, Accent};
    s.editor.doc.score = withLift(s.editor.score(), accent, 4);
    s.keys("Ctrl+A ; B");
    CHECK(s.input.message() == "2 markings are back at their standard height.");
    for (const MarkRef& mark : marksIn(s.editor.score(), {0, {0, 0}, {8, 0}, 1}))
        CHECK(liftOf(s.editor.score(), mark) == 0);
    s.keys("; B");
    CHECK(s.input.message() == "Everything here is at its standard height already.");
}

TEST_CASE("Markings that meet trade places, and nothing is lost")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6 ; W Right ; 3 ; N");
    Score score = withLyrics(s.editor.score(), 0, 0, {0, 0}, {"one", "two"}).score;
    const Moment there{0, {1, 4}};
    score = withMarkMoved(score, forte, there);
    CHECK(describeMark(score, forte) == "Dynamic p");
    CHECK(describeMark(score, {MarkRef::Dynamic, 0, 0, there}) == "Dynamic f");
    score = withMarkMoved(score, {MarkRef::Lyric, 0, 0, {0, 0}}, there);
    CHECK(lyricsFrom(score, 0, 0, {0, 0}) == "two one");
    score = withMarkMoved(score, {MarkRef::Sign, 0, 0, {0, 0}, Trill}, there);
    CHECK(markExists(score, {MarkRef::Sign, 0, 0, there, Trill}));
    CHECK(markExists(score, {MarkRef::Sign, 0, 0, {0, 0}, Turn}));
    CHECK(problemsIn(score) == "");
    // Bar 1 keeps a tempo.
    CHECK_FALSE(canMoveMark(score, {MarkRef::Tempo, 0, 0, {0, 0}}, {1, 0}));
}

TEST_CASE("A crescendo keeps its length when it moves, up to the end of the score")
{
    const Score score = withHairpin(makeScore({violin()}, 3), 0, {0, 0}, {1, 0}, Mark::Crescendo);
    const Score moved = withMarkMoved(score, {MarkRef::Hairpin, 0, 0, {0, 0}}, {2, {1, 2}});
    REQUIRE(moved.bar(0, 2).marks.size() == 1);
    CHECK(moved.bar(0, 2).marks[0].length == Fraction(1, 2));
    CHECK(moved.bar(0, 0).marks.empty());
}

TEST_CASE("A new marking starts at its standard height")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; A ; W M M Up M Up Esc");
    CHECK(liftOf(s.editor.score(), {MarkRef::Sign, 0, 0, {0, 0}, Accent}) == 1);
    CHECK(liftOf(s.editor.score(), {MarkRef::Sign, 0, 0, {0, 0}, Trill}) == 1);
    s.keys("; A ; A ; W ; W");
    CHECK(liftOf(s.editor.score(), {MarkRef::Sign, 0, 0, {0, 0}, Accent}) == 0);
    CHECK(liftOf(s.editor.score(), {MarkRef::Sign, 0, 0, {0, 0}, Trill}) == 0);
}

TEST_CASE("Moved markings are saved, and older files still open")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6 ; A ; R ; C");
    Score score = withLyrics(s.editor.score(), 0, 0, {0, 0}, {"la"}).score;
    score = *withChords(score, 0, {0, 0}, "Am");
    const std::vector<MarkRef> all = marksIn(score, {0, {0, 0}, {8, 0}});
    REQUIRE(all.size() == 7);
    int lift = -4;
    for (const MarkRef& mark : all)
        score = withLift(score, mark, lift += lift == -1 ? 2 : 1);
    const Score back = readScore(writeScore(score));
    for (const MarkRef& mark : all) {
        INFO(describeMark(score, mark));
        CHECK(liftOf(back, mark) != 0);
        CHECK(liftOf(back, mark) == liftOf(score, mark));
    }
    std::string text = writeScore(s.editor.score());
    text.replace(text.find("\"version\": 4"), 12, "\"version\": 3");
    CHECK(marksIn(readScore(text), {0, {0, 0}, {8, 0}}).size() == 5);
    text = writeScore(score);
    text.replace(text.find("Lift\":") + 6, 1, "99");
    CHECK_THROWS_AS(readScore(text), FileError);
}

TEST_CASE("Dragging jumps from note to note, goes in even steps and snaps near the standard height")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6");
    const Score& score = s.editor.score();
    const Layout l = layoutScore(score, 150);
    const PlacedMark& mark = placed(l, forte);
    const Point from{mark.x + 0.5, mark.y - 0.5};
    const auto drag = [&](double right, double down) { return l.landing(score, mark, from, {from.x + right, from.y + down}); };
    CHECK(drag(0.3, 0.7).to == forte.at);
    CHECK(drag(0.3, 0.7).lift == 0);
    CHECK(drag(0, -0.8).lift == 0);
    CHECK(drag(0, 1.3).lift == -3);
    CHECK(drag(0, 1.7).lift == -3);
    CHECK(drag(0, 1.8).lift == -4);
    CHECK(drag(0, -2).lift == 4);
    const double next = l.slotAt(0, {0, {1, 4}})->x - mark.x;
    CHECK(drag(next * 0.45, 0).to == forte.at);
    CHECK(drag(next * 0.55, 0).to == Moment{0, {1, 4}});
    CHECK(drag(next * 0.55, 0).lift == 0);
    // On another line of music it snaps to the height there.
    const Layout narrow = layoutPages(score, {60, 300});
    REQUIRE(narrow.systems.size() > 1);
    const PlacedMark& first = placed(narrow, forte);
    const double down = narrow.systems[1].lines[0].dynamics - first.y;
    const auto landing = narrow.landing(score, first, {0, 0}, {0, down + 0.4});
    CHECK(landing.to.bar >= narrow.systems[1].firstBar);
    CHECK(landing.to.bar <= narrow.systems[1].lastBar);
    CHECK(landing.lift == 0);
}

TEST_CASE("A moved marking has its room on the page")
{
    Session s;
    s.keys("I 5 C D E F Esc Ctrl+Home ; 6");
    const Score score = withLift(s.editor.score(), forte, -20);
    const Layout before = layoutScore(s.editor.score(), 150);
    const Layout after = layoutScore(score, 150);
    CHECK(after.systems[0].staffTops[1] > before.systems[0].staffTops[1] + 5);
    CHECK(placed(after, forte).bottom < after.systems[0].staffTops[1]);
}
