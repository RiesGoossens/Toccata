#include "helpers.h"
#include "layout/layout.h"
#include "model/instruments.h"
#include "playback/sequence.h"
#include "random_edits.h"

#include <algorithm>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;

namespace {
// A session with other instruments.
int glyphs(const Layout& l, char32_t symbol) { return int(std::ranges::count(l.glyphs, symbol, &Glyph::symbol)); }
}

TEST_CASE("Random edits of every kind leave a sound score")
{
    for (unsigned seed = 1; seed <= 4; ++seed) {
        RandomEdits random(seed);
        for (int i = 0; i < 1500; ++i) {
            random.step();
            INFO("seed " << seed << ", step " << i);
            REQUIRE(problemsIn(random.score) == "");
            REQUIRE(writeEvent(withoutBrokenTies(random.score), 0, 0, {0, 0}, {1, 64}, {}).barCount() == random.score.barCount());
            REQUIRE(withoutBrokenTies(random.score).staves == random.score.staves);
        }
    }
}

TEST_CASE("A new time signature keeps every sound at its time")
{
    RandomEdits random(5);
    for (int i = 0; i < 600; ++i) {
        random.step();
        // Tempo changes go to the start of the new bar that they fall in, which is another place.
        for (int bar = 1; bar < random.score.barCount(); ++bar)
            random.score.barInfo[size_t(bar)].tempo = 0;
        // Repeats go to the nearest barline, and some signs depend on the length of the first of the tied notes.
        Score score = mapNotes(random.score, {0, {0, 0}, {random.score.barCount(), 0}, 2}, [](Event& e, int, Moment) {
            e.graces.clear();
            e.articulations &= ~(ornaments | tremolos | arpeggios | Glissando | breaths);
        });
        for (BarInfo& info : score.barInfo) {
            info.repeatStart = false;
            info.repeatEnd = 0;
            info.endings = 0;
            info.signs = 0;
            info.jump = Jump::None;
        }
        for (const auto& [beats, unit] : {std::pair(3, 4), std::pair(6, 8), std::pair(7, 8), std::pair(4, 4)}) {
            const Score changed = withTime(score, 0, score.barCount(), beats, unit);
            REQUIRE(problemsIn(changed) == "");
            // A quintuplet that starts on a 32nd cannot always be cut at the barline. It then becomes
            // normal notes, a little beside their time.
            const auto fives = [](const Score& s) {
                int out = 0;
                for (const StaffPtr& staff : s.staves) {
                    for (const BarPtr& bar : staff->bars) {
                        for (const Voice& voice : bar->voices)
                            out += int(std::ranges::count(voice.events, 5, &Event::tupletNotes));
                    }
                }
                return out;
            };
            if (fives(changed) < fives(score))
                continue;
            const Sequence a = makeSequence(score);
            const Sequence b = makeSequence(changed);
            REQUIRE(a.notes.size() == b.notes.size());
            for (size_t n = 0; n < a.notes.size(); ++n) {
                REQUIRE(a.notes[n].start == Catch::Approx(b.notes[n].start).margin(1e-9));
                REQUIRE(a.notes[n].end == Catch::Approx(b.notes[n].end).margin(1e-9));
                REQUIRE(a.notes[n].key == b.notes[n].key);
                REQUIRE(a.notes[n].staff == b.notes[n].staff);
            }
        }
    }
}

TEST_CASE("Going to 3/4 and back restores the bars")
{
    Session s;
    s.keys("I 7 C D 6 E F Esc G");
    s.input.submitPrompt("1");
    s.keys("Shift+T");
    REQUIRE(s.input.prompt() == PromptKind::Time);
    s.input.submitPrompt("3/4");
    CHECK(s.violinPart().starts_with("C5~/2. | C5/4 D5~/2 | D5/2 E5~/4 | E5/4 F5/2 | -"));
    s.keys("Shift+T");
    s.input.submitPrompt("4/4");
    CHECK(s.violinPart().starts_with("C5/1 | D5/1 | E5/2 F5/2 | -"));
    s.keys("Shift+T");
    s.input.submitPrompt("5/7");
    CHECK(s.input.messageIsError());
}

TEST_CASE("Signatures apply up to the next change, or to the selection")
{
    Session s;
    s.keys("W W Shift+K");
    s.input.submitPrompt("D");
    s.keys("B B Shift+K");
    s.input.submitPrompt("Bb");
    CHECK(s.editor.score().barInfo[1].fifths == -2);
    CHECK(s.editor.score().barInfo[2].fifths == 2);
    CHECK(s.editor.score().barInfo[7].fifths == 2);
    s.keys("V W W Shift+K"); // selects bars 1 and 2
    s.input.submitPrompt("F#m");
    CHECK(s.editor.score().barInfo[1].fifths == 3);
    CHECK(s.editor.score().barInfo[2].fifths == 2);
}

TEST_CASE("Keys can be typed the usual ways")
{
    CHECK(keyFromText("D") == 2);
    CHECK(keyFromText("bb") == -2);
    CHECK(keyFromText("b") == 5);
    CHECK(keyFromText("Bm") == 2);
    CHECK(keyFromText("F# minor") == 3);
    CHECK(keyFromText("Ebm") == -6);
    CHECK_FALSE(keyFromText("H"));
    CHECK_FALSE(keyFromText("G#"));
    CHECK_FALSE(keyFromText(""));
}

TEST_CASE("Notes follow the key signature and print only what differs")
{
    Other s({"violin"}, 4, BarInfo{4, 4, 2});
    s.keys("I F C 0 F F");
    CHECK(s.part(0).starts_with("F#4/4 C#4/4 F4/4 F4/4"));
    const Layout l = layoutScore(s.editor.score(), 200);
    CHECK(glyphs(l, 0xE262) == 2); // the key signature
    CHECK(glyphs(l, 0xE261) == 1);
}

TEST_CASE("Copy, paste, cut and delete")
{
    Session s;
    s.keys("I 5 C D E F 7 G Esc G");
    s.input.submitPrompt("1");
    s.keys("Y 2 N W W P");
    CHECK(s.violinPart().starts_with("C5/4 D5/4 E5/4 F5/4 | G5/1 | C5/4 D5/4 r/2 | -"));
    s.keys("G");
    s.input.submitPrompt("1");
    s.keys("D 1 M");
    CHECK(s.violinPart().starts_with("- | G5/1 | C5/4 D5/4 r/2 | -"));
    s.keys("W Ctrl+X W W Ctrl+V");
    CHECK(s.violinPart().starts_with("- | - | C5/4 D5/4 r/2 | G5/1 | -"));
    CHECK(problemsIn(s.editor.score()) == "");
    s.keys("Ctrl+Z Ctrl+Z Ctrl+Z Ctrl+Z");
    CHECK(s.violinPart().starts_with("C5/4 D5/4 E5/4 F5/4 | G5/1 | -"));
}

TEST_CASE("Copied music survives later changes to where it came from")
{
    Session s;
    s.keys("I 7 C Esc Y 1 M D 1 M W P");
    CHECK(s.violinPart().starts_with("- | C5/1 | -"));
}

TEST_CASE("Selecting with V and with Shift")
{
    Session s;
    s.keys("I 5 C D E F G Esc G");
    s.input.submitPrompt("1");
    s.keys("L V L L");
    CHECK(s.editor.doc.selection == Range{0, {0, {1, 4}}, {1, 0}});
    s.keys("J");
    CHECK(s.editor.doc.selection->lastStaff() == 1);
    s.keys("Esc");
    CHECK_FALSE(s.editor.doc.selection);
    s.keys("G");
    s.input.submitPrompt("1");
    s.keys("Ctrl+Shift+Right");
    CHECK(s.editor.doc.selection == Range{1, {0, 0}, {1, 0}});
    s.keys("Ctrl+Shift+Right");
    CHECK(s.editor.doc.selection == Range{1, {0, 0}, {2, 0}});
    s.keys("Right");
    CHECK_FALSE(s.editor.doc.selection);
}

TEST_CASE("Selecting backwards includes the note it started on")
{
    Session s;
    s.keys("I 5 C D E F Esc Shift+Left");
    CHECK(s.editor.doc.selection == Range{0, {0, {1, 2}}, {1, 0}});
}

TEST_CASE("Two staves are copied, sent and moved together")
{
    Other s({"violin", "viola", "cello"});
    s.keys("I 7 C Esc J I 7 E Esc K V J Shift+Up");
    CHECK(s.part(0).starts_with("C#5/1"));
    CHECK(s.part(1).starts_with("F4/1"));
    s.keys("Shift+Down Y W P");
    CHECK(s.part(0).starts_with("C5/1 | C5/1"));
    CHECK(s.part(1).starts_with("E4/1 | E4/1"));
    s.keys("Esc J P"); // starts one staff lower
    CHECK(s.part(1).starts_with("E4/1 | C5/1"));
    CHECK(s.part(2).starts_with("- | E4/1"));
    CHECK(problemsIn(s.editor.score()) == "");
}

TEST_CASE("The last action can be repeated elsewhere")
{
    Session s;
    s.keys("I 7 C D E F Esc G");
    s.input.submitPrompt("1");
    s.keys("D 1 M W W .");
    CHECK(s.violinPart().starts_with("- | D5/1 | - | F5/1"));
    s.keys("W T 1 M");
    s.input.submitPrompt("-8");
    s.keys("B B .");
    CHECK(s.violinPart().starts_with("- | D4/1 | - | F4/1"));
    // The same amount as was selected.
    s.keys("G");
    s.input.submitPrompt("1");
    s.keys("V W W D Esc G");
    s.input.submitPrompt("3");
    s.keys(".");
    CHECK(s.violinPart().starts_with("- | - | - | - | -"));
    Session fresh;
    fresh.keys(".");
    CHECK(fresh.input.messageIsError());
}

TEST_CASE("Ties while writing and afterwards")
{
    Session s;
    s.keys("I 5 C 4 T 5 D D Esc");
    CHECK(s.violinPart().starts_with("C5~/4 C5/8 D5/4 D5/4 r/8"));
    s.keys("H Q T");
    CHECK(s.violinPart().starts_with("C5~/4 C5/8 D5~/4 D5/4 r/8"));
    s.keys("NumEnter");
    CHECK(s.violinPart().starts_with("C5~/4 C5/8 D5/4 D5/4 r/8"));
    s.keys("H Q T");
    CHECK(s.input.messageIsError());
    Session t;
    t.keys("I T");
    CHECK(t.input.messageIsError());
}

TEST_CASE("Pressing dots and accidentals twice doubles them")
{
    Session s;
    s.keys("I 6 . . = = C");
    CHECK(s.violinPart().starts_with("C##5/2.. r/8"));
    s.keys(". - - - D");
    CHECK(s.violinPart().starts_with("C##5/2.. D5~/8 | D5/4. r/8"));
    s.keys("Esc G");
    s.input.submitPrompt("1");
    s.keys("- -");
    CHECK(s.violinPart().starts_with("Cbb5/2.."));
    // Two dots on a 32nd would be too fine.
    s.keys("I 2 . . C Esc");
    CHECK(problemsIn(s.editor.score()) == "");
    CHECK(s.editor.inputDuration.dots == 0);
}

TEST_CASE("Semitones are spelled to suit the key")
{
    CHECK(transposeSemitones({0, 0, 4}, 1, 0) == Pitch{0, 1, 4});
    CHECK(transposeSemitones({1, 0, 4}, -1, 0) == Pitch{1, -1, 4});
    CHECK(transposeSemitones({2, 0, 4}, 1, 0) == Pitch{3, 0, 4});
    CHECK(transposeSemitones({6, 0, 4}, 1, 0) == Pitch{0, 0, 5});
    CHECK(transposeSemitones({5, 0, 4}, 1, -2) == Pitch{6, -1, 4});
    CHECK(transposeSemitones({3, 2, 4}, 1, 0).midi() == Pitch{3, 2, 4}.midi() + 1);
}

TEST_CASE("Inserting and removing bars affects every staff")
{
    Session s;
    s.keys("I 7 C D Esc J I E F Esc G");
    s.input.submitPrompt("2");
    s.keys("Ctrl+B");
    CHECK(s.violinPart().starts_with("C5/1 | - | D5/1"));
    CHECK(s.editor.score().barCount() == 9);
    s.keys("Ctrl+Delete Ctrl+Delete");
    CHECK(s.violinPart().starts_with("C5/1 | -"));
    CHECK(s.editor.score().barCount() == 7);
    s.keys("V A A Esc");
    for (int i = 0; i < 9; ++i)
        s.keys("Ctrl+Delete");
    CHECK(s.editor.score().barCount() == 1);
    CHECK(problemsIn(s.editor.score()) == "");
}

TEST_CASE("Notes cannot leave the range that files and playback allow")
{
    Session s;
    s.keys("I C");
    for (int i = 0; i < 60; ++i)
        s.keys("Shift+E Shift+G Shift+C");
    s.keys("Esc");
    for (int i = 0; i < 60; ++i)
        s.keys("= - K Ctrl+Up Up Shift+Up");
    for (int i = 0; i < s.editor.score().barCount(); ++i) {
        for (const Event& e : s.editor.score().bar(0, i).voices[0].events) {
            for (const Note& n : e.notes)
                CHECK((n.pitch().midi() >= 0 && n.pitch().midi() <= 127 && std::abs(n.pitch().alter) <= 2));
        }
    }
}

TEST_CASE("Clefs and written octaves")
{
    Other s({"cello", "doublebass", "tenor", "piano"}, 2);
    REQUIRE(s.editor.score().staffCount() == 5);
    const Layout l = layoutScore(s.editor.score(), 200);
    CHECK(glyphs(l, 0xE062) == 3);
    CHECK(glyphs(l, 0xE052) == 1);
    CHECK(glyphs(l, 0xE050) == 1);
    CHECK(glyphs(l, 0xE000) == 1); // the brace
    CHECK(s.editor.score().staffName(3) == "Piano, right hand");
    // The first note is near the middle line as written, so an octave lower in sound for the bass.
    s.keys("I D Esc J I D Esc J I B Esc");
    CHECK(s.part(0).starts_with("D3/4"));
    CHECK(s.part(1).starts_with("D2/4"));
    CHECK(s.part(2).starts_with("B3/4"));
    CHECK(s.editor.describePosition().find("B4") != std::string::npos);
    const Layout after = layoutScore(s.editor.score(), 200);
    for (int staff = 0; staff < 3; ++staff) {
        const double middle = after.slotAt(staff, {0, 0})->top + 2;
        CHECK(std::ranges::any_of(after.glyphs, [&](const Glyph& g) { return g.symbol == 0xE0A4 && g.at.y == middle; }));
    }
}

TEST_CASE("Two of the same instrument are numbered")
{
    const Score s = makeScore({violin(), violin(), viola()}, 1);
    CHECK(s.staffName(0) == "Violin 1");
    CHECK(s.staffName(1) == "Violin 2");
    CHECK(s.staffName(2) == "Viola");
}

TEST_CASE("Beams follow the beat")
{
    const auto beams = [](int beats, int unit, int notes) {
        Other s({"violin"}, 1, BarInfo{beats, unit, 0});
        s.keys("I 4");
        for (int i = 0; i < notes; ++i)
            s.keys("B");
        return layoutScore(s.editor.score(), 200).beams.size();
    };
    CHECK(beams(4, 4, 8) == 4);
    CHECK(beams(6, 8, 6) == 2);
    CHECK(beams(3, 8, 3) == 1);
    CHECK(beams(5, 8, 5) == 2);
    CHECK(beams(7, 8, 7) == 3);
    CHECK(beams(12, 8, 12) == 4);
}

TEST_CASE("Signatures have room in the layout")
{
    Session s;
    s.keys("I 5");
    for (int i = 0; i < 8; ++i)
        s.keys("C D E F");
    s.keys("Esc G");
    s.input.submitPrompt("3");
    s.keys("Shift+K");
    s.input.submitPrompt("F#");
    s.keys("W Shift+T");
    s.input.submitPrompt("12/8");
    s.keys("W Shift+K");
    s.input.submitPrompt("C");
    for (double width : {60.0, 100.0, 200.0}) {
        const Layout l = layoutScore(s.editor.score(), width);
        for (const Slot& slot : l.slots) {
            CHECK(slot.x >= l.musicStart[slot.at.bar]);
            CHECK(slot.x < l.barEnd[slot.at.bar]);
        }
        for (double end : l.barEnd)
            CHECK(end <= width);
    }
}

TEST_CASE("The layout finds what is under the pointer")
{
    Session s;
    s.keys("I 5 C D E F G A 6 B Esc");
    const Layout l = layoutScore(s.editor.score(), 150);
    for (const Slot& slot : l.slots) {
        const auto hit = l.hitTest({slot.x + 0.6, slot.top + 1.5});
        REQUIRE(hit);
        CHECK(hit->staff == slot.staff);
        CHECK(hit->at == slot.at);
        CHECK(hit->fromMiddle == 1);
    }
    CHECK_FALSE(l.hitTest({50, -100}));
}

TEST_CASE("Writing at a place: new notes, chords, and written octaves")
{
    Other s({"doublebass"}, 2);
    s.keys("I 5");
    const auto place = [&](const char* offset, int position) {
        s.input.run("note.place", {{"staff", "0"}, {"bar", "0"}, {"offset", offset}, {"position", std::to_string(position)}});
    };
    const int middle = middleLine(Clef::Bass);
    place("1/4", middle);
    CHECK(s.part(0).starts_with("r/4 D2/4 r/2"));
    place("1/4", middle + 2);
    CHECK(s.part(0).starts_with("r/4 [D2 F2]/4 r/2"));
    place("5/4", middle);
    CHECK(s.input.messageIsError());
    place("1/3", middle);
    CHECK(s.input.messageIsError());
    CHECK(s.editor.doc.cursor == Moment{0, {1, 2}});
}

TEST_CASE("A tempo keeps its name when bars are inserted or removed")
{
    Score score = makeScore({violin()}, 6);
    score.barInfo[0].tempo = 84;
    score.barInfo[0].tempoText = "Andante";
    score.barInfo[2].tempo = 132;
    score.barInfo[2].tempoText = "Allegro";

    const Score inserted = insertBars(score, 0, 2);
    CHECK((inserted.barInfo[0].tempo == 84 && inserted.barInfo[0].tempoText == "Andante"));
    CHECK((inserted.barInfo[2].tempo == 0 && inserted.barInfo[2].tempoText.empty()));

    const Score removed = removeBars(score, 0, 1);
    CHECK((removed.barInfo[0].tempo == 84 && removed.barInfo[0].tempoText == "Andante"));
    const Score later = removeBars(score, 1, 4);
    CHECK((later.barInfo[1].tempo == 132 && later.barInfo[1].tempoText == "Allegro"));
}
