#include "helpers.h"
#include "layout/layout.h"
#include "random_edits.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <cmath>

using namespace toccata;

namespace {
int digitsIn(const Layout& l) { return int(std::ranges::count_if(l.glyphs, [](const Glyph& g) { return g.symbol >= 0xE080 && g.symbol <= 0xE089; })); }
}

TEST_CASE("Pages hold their systems, in order")
{
    for (unsigned seed = 31; seed <= 33; ++seed) {
        RandomEdits random(seed);
        for (int i = 0; i < 400; ++i) {
            random.step();
            if (i % 8)
                continue;
            INFO("seed " << seed << ", step " << i);
            const Layout l = layoutPages(random.score, {105, 158, i % 16 == 0, "Violin"});
            REQUIRE(l.pages >= 1);
            int bar = 0;
            for (size_t s = 0; s < l.systems.size(); ++s) {
                const System& system = l.systems[s];
                REQUIRE(system.firstBar == bar);
                bar = system.lastBar + 1;
                const double page = std::floor(system.top / l.pageHeight);
                REQUIRE(page < l.pages);
                if (l.fits) {
                    REQUIRE(system.highest >= page * l.pageHeight - 0.01);
                    REQUIRE(system.lowest <= (page + 1) * l.pageHeight - 2);
                }
                if (s > 0)
                    REQUIRE(system.highest >= l.systems[s - 1].lowest - 0.001);
            }
            REQUIRE(bar == random.score.barCount());
            for (const Glyph& g : l.glyphs) {
                INFO("symbol " << std::hex << uint32_t(g.symbol) << std::dec << " at " << g.at.x << ", " << g.at.y << " scale " << g.scale << " bars " << random.score.barCount());
                REQUIRE((g.at.x > -6 && g.at.x < 109)); // a tall brace may reach into the margin
            }
        }
    }
}

TEST_CASE("Empty bars are joined in a part, up to a change or music")
{
    Score score = makeScore({violin(), viola()}, 20);
    score = writeEvent(score, 1, 0, {3, 0}, {1, 1}, {{*Pitch::fromName("C4")}});
    score = withKey(score, 10, 20, 2);
    const PageFormat format{105, 158, true, "Viola"};
    const Layout part = layoutPages(partOf(score, score.staves[1]->part), format);
    // 3 bars, the note, 6 bars, 10 bars: digits 3, 6, 1, 0 and the 4/4.
    CHECK(digitsIn(part) == 6);
    CHECK(part.barEnd[1] == part.barEnd[2]);
    CHECK(part.barEnd[3] > part.barStart[3] + 3);
    CHECK(digitsIn(layoutPages(score, {105, 158, false, ""})) == 4);
    CHECK(partOf(score, score.staves[1]->part).staffCount() == 1);
}

TEST_CASE("Long scores get numbered pages, short ones do not")
{
    const auto has = [](const Layout& l, const std::string& text) { return std::ranges::any_of(l.labels, [&](const Label& x) { return x.text == text; }); };
    Score score = makeScore({violin()}, 200);
    score.title = "Song";
    const Layout l = layoutPages(score, {105, 158, false, "Violin"});
    REQUIRE(l.pages > 1);
    CHECK(has(l, "1"));
    CHECK(has(l, "Violin, 2"));
    CHECK(has(l, "Song"));
    CHECK_FALSE(has(layoutPages(makeScore({violin()}, 3), {105, 158, false, "Violin"}), "1"));
}

TEST_CASE("A score that is too tall for the page says so")
{
    CHECK_FALSE(layoutPages(makeScore(allInstruments(), 4), {105, 100}).fits);
    CHECK(layoutPages(makeScore(allInstruments(), 4), {210, 300}).fits);
}
