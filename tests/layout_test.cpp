#include "helpers.h"
#include "layout/layout.h"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;

namespace {
int count(const Layout& layout, char32_t symbol)
{
    return int(std::ranges::count(layout.glyphs, symbol, &Glyph::symbol));
}
const Glyph& first(const Layout& layout, char32_t symbol)
{
    return *std::ranges::find(layout.glyphs, symbol, &Glyph::symbol);
}
}

TEST_CASE("An empty score shows clefs and whole-bar rests")
{
    const Layout l = layoutScore(makeScore({violin(), viola()}, 8), 150);
    CHECK(count(l, 0xE4E3) == 16);
    CHECK(count(l, 0xE050) == int(l.systems.size()));
    CHECK(count(l, 0xE05C) == int(l.systems.size()));
    CHECK(l.systems.front().firstBar == 0);
    CHECK(l.systems.back().lastBar == 7);
}

TEST_CASE("Clefs decide where a note is drawn")
{
    Session s;
    s.keys("I 5 C Esc S 1 M");
    s.input.submitPrompt("vio");
    const Layout l = layoutScore(s.editor.score(), 150);
    const double violinTop = l.slotAt(0, {0, 0})->top;
    const double violaTop = l.slotAt(1, {0, 0})->top;
    std::vector<double> heads;
    for (const Glyph& g : l.glyphs) {
        if (g.symbol == 0xE0A4)
            heads.push_back(g.at.y);
    }
    REQUIRE(heads.size() == 2);
    CHECK(heads[0] == Catch::Approx(violinTop + 1.5)); // C5: third space
    CHECK(heads[1] == Catch::Approx(violaTop - 1.5));  // C5: above the first ledger line
}

TEST_CASE("Accidentals print once per bar")
{
    Session s;
    s.keys("I = F F 0 F F 5 F");
    const Layout l = layoutScore(s.editor.score(), 150);
    CHECK(count(l, 0xE262) == 1);
    CHECK(count(l, 0xE261) == 1);
}

TEST_CASE("A tied accidental is not printed again after the barline")
{
    Session s;
    s.keys("I 6 . C 6 = F");
    CHECK(count(layoutScore(s.editor.score(), 150), 0xE262) == 1);
    CHECK(layoutScore(s.editor.score(), 150).ties.size() == 1);
}

TEST_CASE("Short notes are beamed within a beat, single ones get flags")
{
    Session s;
    s.keys("I 4 C D 3 E F G A 4 B R R B");
    const Layout l = layoutScore(s.editor.score(), 150);
    CHECK(l.beams.size() == 3); // one for the 8ths, two for the 16ths
    CHECK(count(l, 0xE241) == 2);
}

TEST_CASE("Notes stay inside their bar and systems fit the page")
{
    Session s;
    s.keys("I 4 C D E F G A B C D E F G 3 A B C D E F G A B C D E F G A B 7 C D E F G A B C D E F G");
    for (double width : {60.0, 100.0, 150.0, 300.0}) {
        const Layout l = layoutScore(s.editor.score(), width);
        for (const Slot& slot : l.slots) {
            CHECK(slot.x >= l.barStart[slot.at.bar]);
            CHECK(slot.x < l.barEnd[slot.at.bar]);
        }
        for (double end : l.barEnd)
            CHECK(end <= width);
    }
}

TEST_CASE("The playback marker moves steadily forward")
{
    Session s;
    s.keys("I C D 4 E F 6 G Esc");
    const Layout l = layoutScore(s.editor.score(), 150);
    double last = 0;
    for (int i = 0; i < 64; ++i) {
        const double x = l.xAt({0, {i, 64}});
        CHECK(x >= last);
        last = x;
    }
    CHECK(l.xAt({0, 0}) == Catch::Approx(first(l, 0xE0A4).at.x));
}

TEST_CASE("Notes far outside the staff get room")
{
    Session s;
    s.keys("I 5 C K K D E F Esc J I C J J J D E F");
    const Layout l = layoutScore(s.editor.score(), 150);
    const System& system = l.systems.front();
    CHECK(system.highest > 0);
    for (const Glyph& g : l.glyphs)
        CHECK(g.at.y > 0);
    CHECK(system.staffTops[1] - system.staffTops[0] >= 10.499);
    // Violin notes low, viola notes high: the staves must move apart.
    Session t;
    t.keys("I 5 C J J Esc J I C K K K");
    const Layout close = layoutScore(t.editor.score(), 150);
    double violinLowest = 0;
    double violaHighest = 1e9;
    for (const Glyph& g : close.glyphs) {
        if (g.symbol != 0xE0A4)
            continue;
        if (g.event == t.editor.score().bar(0, 0).voices[0].events[0].id)
            violinLowest = g.at.y;
        else
            violaHighest = g.at.y;
    }
    CHECK(violinLowest + 2 < violaHighest);
}
