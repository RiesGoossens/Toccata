#include "helpers.h"
#include "model/edit.h"

#include <catch2/catch_test_macros.hpp>
#include <random>

using namespace toccata;

namespace {
const Fraction quarter(1, 4);
const Pitch c5{0, 0, 5};
const Pitch d5{1, 0, 5};
Score violinScore(int bars) { return makeScore({violin()}, bars); }
}

TEST_CASE("Pitches know their name and MIDI number")
{
    CHECK(Pitch{0, 0, 4}.midi() == 60);
    CHECK(Pitch{0, 1, 4}.midi() == Pitch{1, -1, 4}.midi());
    CHECK(Pitch{0, 1, 4} != Pitch{1, -1, 4});
    CHECK(Pitch{3, 1, 4}.name() == "F#4");
    CHECK(Pitch::fromDiatonic(-1) == Pitch{6, 0, -1});
}

TEST_CASE("Moving by scale steps stays in the key; octaves are exact")
{
    CHECK(transposeDiatonic({3, 1, 4}, -7, 0) == Pitch{3, 1, 3});
    CHECK(transposeDiatonic(c5, 2, 0) == Pitch{2, 0, 5});
    CHECK(transposeDiatonic({1, 0, 4}, 2, 2) == Pitch{3, 1, 4}); // D up a third in D major is F sharp
    CHECK(keyAlter(-2, 2) == -1);                               // E flat in B flat major
    CHECK(keyAlter(-2, 5) == 0);
}

TEST_CASE("Durations are exact")
{
    CHECK(Duration{NoteValue::Quarter, 1}.length() == Fraction(3, 8));
    CHECK(Duration::fromLength({7, 16}) == Duration{NoteValue::Quarter, 2});
    CHECK_FALSE(Duration::fromLength({5, 16}));
}

TEST_CASE("Writing a note fills the rest of the bar with rests on the beat")
{
    const Score s = writeEvent(violinScore(1), 0, 0, {0, 0}, {1, 8}, {{c5}});
    CHECK(describeStaff(s, 0) == "C5/8 r/8 r/4 r/2");
    CHECK(problemsIn(s) == "");
}

TEST_CASE("A note over a barline is split and tied")
{
    const Score s = writeEvent(violinScore(2), 0, 0, {0, {3, 4}}, {1, 1}, {{c5}});
    CHECK(describeStaff(s, 0) == "r/2 r/4 C5~/4 | C5/2. r/4");
    CHECK(problemsIn(s) == "");
}

TEST_CASE("Writing past the end adds bars to every staff")
{
    const Score s = writeEvent(makeScore({violin(), viola()}, 1), 0, 0, {1, 0}, quarter, {{c5}});
    CHECK(s.barCount() == 2);
    CHECK(describeStaff(s, 1) == "- | -");
    CHECK(problemsIn(s) == "");
}

TEST_CASE("Overwriting cuts what was there and drops broken ties")
{
    Score s = writeEvent(violinScore(2), 0, 0, {0, {3, 4}}, {1, 1}, {{c5}});
    s = writeEvent(s, 0, 0, {1, 0}, quarter, {{d5}});
    CHECK(describeStaff(s, 0) == "r/2 r/4 C5/4 | D5/4 r/4 r/4 r/4");
    s = writeEvent(violinScore(1), 0, 0, {0, 0}, {1, 1}, {{c5}});
    s = writeEvent(s, 0, 0, {0, quarter}, quarter, {{d5}});
    CHECK(describeStaff(s, 0) == "C5/4 D5/4 r/2");
}

TEST_CASE("Edits leave the old score alone and share untouched bars")
{
    const Score before = writeEvent(violinScore(4), 0, 0, {0, 0}, quarter, {{c5}});
    const std::string text = describeStaff(before, 0);
    const Score after = writeEvent(before, 0, 0, {2, 0}, quarter, {{d5}});
    CHECK(describeStaff(before, 0) == text);
    CHECK(before.staves[0]->bars[0] == after.staves[0]->bars[0]);
    CHECK(before.staves[0]->bars[2] != after.staves[0]->bars[2]);
}

TEST_CASE("Copying to an offset splits at the new barlines")
{
    Score s = writeEvent(violinScore(2), 0, 0, {0, 0}, {1, 1}, {{c5}});
    s = copyRange(s, {0, {0, 0}, {1, 0}}, 0, {1, {1, 2}});
    CHECK(describeStaff(s, 0) == "C5/1 | r/2 C5~/2 | C5/2 r/2");
    CHECK(problemsIn(s) == "");
}

TEST_CASE("Copying a range that runs past the end stops at the end")
{
    Score s = writeEvent(violinScore(2), 0, 0, {1, 0}, {1, 1}, {{c5}});
    s = copyRange(s, {0, {1, 0}, {5, quarter}}, 0, {0, 0});
    CHECK(describeStaff(s, 0) == "C5/1 | C5/1");
}

TEST_CASE("An accidental lasts until the end of the bar")
{
    const Score s = writeEvent(violinScore(2), 0, 0, {0, 0}, quarter, {{{3, 1, 5}}});
    const int f5 = Pitch{3, 0, 5}.diatonic();
    CHECK(alterInForce(s, 0, {0, quarter}, f5) == 1);
    CHECK(alterInForce(s, 0, {0, quarter}, f5 - 7) == 0);
    CHECK(alterInForce(s, 0, {1, 0}, f5) == 0);
}

TEST_CASE("Random edits always leave full bars and unique IDs")
{
    std::mt19937 random(1);
    const auto pick = [&](int n) { return int(random() % n); };
    Score s = makeScore({violin(), viola()}, 4);
    for (int i = 0; i < 2000; ++i) {
        const int staff = pick(2);
        const Moment at{pick(s.barCount()), {pick(32), 32}};
        const Fraction length = Duration{NoteValue(pick(6)), pick(2)}.length();
        // Dotted 32nds are allowed; anything finer cannot be entered.
        if (!length.isMultipleOf({1, 64}))
            continue;
        if (pick(5) == 0 && s.barCount() < 40)
            s = copyRange(s, {staff, at, advance(s, at, length)}, pick(2), {pick(s.barCount()), {pick(4), 4}});
        else
            s = writeEvent(s, staff, 0, at, length, pick(4) ? std::vector<NewNote>{{{pick(7), 0, 5}}} : std::vector<NewNote>{});
        REQUIRE(problemsIn(s) == "");
    }
}
