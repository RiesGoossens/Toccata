// Repeats, pickup bars, clef changes, grace notes and ornaments.

#include "files/scorefile.h"
#include "helpers.h"
#include "layout/layout.h"
#include "model/edit.h"
#include "model/notation.h"
#include "model/repeats.h"
#include "playback/sequence.h"

#include <algorithm>
#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;
using Catch::Approx;

namespace {

// Bars from text: "|:" and ":|" around the bar's signs, such as "|: 1 :|x3 segno".
Score barsOf(const std::vector<std::string>& bars)
{
    Score score = makeScore({violin()}, int(bars.size()));
    for (size_t bar = 0; bar < bars.size(); ++bar) {
        BarInfo& info = score.barInfo[bar];
        std::stringstream in(bars[bar]);
        for (std::string word; in >> word;) {
            if (word == "|:")
                info.repeatStart = true;
            else if (word.starts_with(":|"))
                info.repeatEnd = word.size() > 2 ? word.back() - '0' : 2;
            else if (word == "segno")
                info.signs |= Segno;
            else if (word == "coda")
                info.signs |= Coda;
            else if (word == "to")
                info.signs |= ToCoda;
            else if (word == "fine")
                info.signs |= Fine;
            else if (word == "DC")
                info.jump = Jump::DaCapo;
            else if (word == "DCfine")
                info.jump = Jump::DaCapoAlFine;
            else if (word == "DCcoda")
                info.jump = Jump::DaCapoAlCoda;
            else if (word == "DScoda")
                info.jump = Jump::DalSegnoAlCoda;
            else if (word == "DSfine")
                info.jump = Jump::DalSegnoAlFine;
            else
                info.endings = endingsFromText(word).value();
        }
    }
    return score;
}

std::string orderOf(const std::vector<std::string>& bars)
{
    std::string out;
    for (int bar : playOrder(barsOf(bars)))
        out += (out.empty() ? "" : " ") + std::to_string(bar + 1);
    return out;
}

int count(const Layout& layout, char32_t symbol) { return int(std::ranges::count(layout.glyphs, symbol, &Glyph::symbol)); }

std::vector<int> keysPlayed(const Score& score)
{
    std::vector<int> out;
    for (const PlayedNote& note : makeSequence(score).notes)
        out.push_back(note.key);
    return out;
}

} // namespace

TEST_CASE("Repeats, endings and signs are played in order")
{
    CHECK(orderOf({"", "", ""}) == "1 2 3");
    CHECK(orderOf({"", ":|", ""}) == "1 2 1 2 3");
    CHECK(orderOf({"", "|:", ":|", ""}) == "1 2 3 2 3 4");
    CHECK(orderOf({"|:", ":|3", ""}) == "1 2 1 2 1 2 3");
    CHECK(orderOf({"|: :|", "|: :|", ""}) == "1 1 2 2 3");
    CHECK(orderOf({":|", ":|", ""}) == "1 1 2 2 3"); // a new repeat starts after the last one
    CHECK(orderOf({"|:", "1 :|", "2", ""}) == "1 2 1 3 4");
    CHECK(orderOf({"|:", "1", "1 :|", "2", "", ":|"}) == "1 2 3 1 4 5 6 5 6");
    CHECK(orderOf({"|:", "1,2 :|", "3", ""}) == "1 2 1 2 1 3 4");
    CHECK(orderOf({"|:", "1 :|", "2 :|", "3"}) == "1 2 1 3 1 4");
    CHECK(orderOf({"|:", "1 :|", "2", "|:", "1 :|", "2"}) == "1 2 1 3 4 5 4 6");
    CHECK(orderOf({"", "fine", "", "DCfine"}) == "1 2 3 4 1 2");
    CHECK(orderOf({"", "fine", "", "DC"}) == "1 2 3 4 1 2");
    CHECK(orderOf({"", "segno", "to", "DScoda", "coda", ""}) == "1 2 3 4 2 3 5 6");
    CHECK(orderOf({"", "to", "DCcoda", "coda :|", ""}) == "1 2 3 1 2 4 4 5");
    // After the jump nothing is repeated, and only the last ending is played.
    CHECK(orderOf({"|:", "1 :|", "2 fine", "", "DCfine"}) == "1 2 1 3 4 5 1 3");
    // Signs that lead nowhere do no harm.
    CHECK(orderOf({"", "DScoda", ""}) == "1 2 1 2 3");
    CHECK(orderOf({"to", "2 :|", "DSfine DC"}) != "");
}

TEST_CASE("Numbers of endings are read and written")
{
    CHECK(endingsFromText("1") == 1u);
    CHECK(endingsFromText("1, 2.") == 3u);
    CHECK(endingsFromText("1-3") == 7u);
    CHECK(endingsFromText("") == 0u);
    CHECK_FALSE(endingsFromText("1-"));
    CHECK_FALSE(endingsFromText("3-1"));
    CHECK_FALSE(endingsFromText("0"));
    CHECK_FALSE(endingsFromText("first"));
    CHECK(endingsText(5) == "1, 3");
}

TEST_CASE("Repeats and endings have keys and can be undone")
{
    Session s;
    s.keys("V W W W / [ V W / 1 L W / 2");
    const std::vector<BarInfo>& info = s.editor.score().barInfo;
    CHECK(info[0].repeatStart);
    CHECK(problemsIn(s.editor.score()) == "");
    s.keys("Esc Ctrl+Z Ctrl+Z Ctrl+Z");
    CHECK_FALSE(s.editor.score().barInfo[0].repeatStart);

    s.keys("Ctrl+Home W / [ W V L / ]");
    CHECK(s.editor.score().barInfo[1].repeatStart);
    CHECK(s.editor.score().barInfo[3].repeatEnd == 2);
    s.keys("Esc / X");
    REQUIRE(s.input.prompt() == PromptKind::Times);
    CHECK(promptStart(s.editor, PromptKind::Times) == "2");
    s.input.submitPrompt("1");
    CHECK(s.input.messageIsError());
    s.input.submitPrompt("4");
    CHECK(s.editor.score().barInfo[3].repeatEnd == 4);
    // The first ending goes back by itself.
    s.keys("W / 1 W / 2");
    CHECK(s.editor.score().barInfo[4].endings == 1u);
    CHECK(s.editor.score().barInfo[4].repeatEnd == 2);
    CHECK(s.editor.score().barInfo[5].endings == 2u);
    CHECK(s.editor.describePosition().find("ending 2") != std::string::npos);
    s.keys("/ 2 / E");
    s.input.submitPrompt("2, 3");
    CHECK(s.editor.score().barInfo[5].endings == 6u);
    s.keys("/ S / U / F / D / O");
    CHECK(s.editor.score().barInfo[5].signs == unsigned(Segno | Coda | ToCoda | Fine));
    CHECK(s.editor.score().barInfo[5].jump == Jump::DaCapoAlFine);
    s.keys("W / S"); // there is one segno
    CHECK_FALSE(s.editor.score().barInfo[5].signs & Segno);
    CHECK(s.editor.score().barInfo[6].signs == unsigned(Segno));
}

TEST_CASE("Repeats are heard")
{
    Session s;
    s.editor.doc.score.barInfo[0].tempo = 240; // a bar takes a second
    s.keys("I 7 C D E Esc");
    CHECK(keysPlayed(s.editor.score()) == std::vector{72, 74, 76});
    s.keys("B / ]");
    const Sequence q = makeSequence(s.editor.score());
    REQUIRE(q.notes.size() == 5);
    CHECK(q.notes[2].start == Approx(2));
    CHECK(q.momentAt(2.5).bar == 0);
    CHECK(q.momentAt(4.5).bar == 2);
    // From the middle, it goes on as usual from there.
    CHECK(makeSequence(s.editor.score(), {1, 0}).notes.size() == 4);
}

TEST_CASE("A tie does not hold on through a repeat")
{
    Session s;
    s.keys("I 7 C T Esc B B / ]"); // C tied over the barline, and the first bar repeated
    Score score = s.editor.score();
    score.barInfo[0].repeatEnd = 2;
    score.barInfo[1].repeatEnd = 0;
    CHECK(keysPlayed(score) == std::vector{72, 72});
}

TEST_CASE("A pickup bar has its own length and no number")
{
    Session s;
    s.keys("I 7 C Esc / P");
    REQUIRE(s.input.prompt() == PromptKind::Pickup);
    s.input.submitPrompt("5");
    CHECK(s.input.messageIsError());
    s.input.submitPrompt("1");
    REQUIRE(s.input.prompt() == PromptKind::None);
    const Score& score = s.editor.score();
    CHECK(score.barCount() == 9);
    CHECK(score.barInfo[0].length() == Fraction(1, 4));
    CHECK(s.editor.describePosition() == "Violin, the pickup bar, empty bar");
    s.keys("I 4 G A Esc");
    CHECK(s.violinPart().starts_with("G4/8 A4/8 | C5/1 | - |"));
    s.keys("G");
    s.input.submitPrompt("1");
    CHECK(s.editor.doc.cursor.bar == 1);
    s.keys("G");
    s.input.submitPrompt("0");
    CHECK(s.editor.doc.cursor.bar == 0);
    s.keys("G");
    s.input.submitPrompt("9");
    CHECK(s.input.message() == "Type a bar number from 0 to 8.");
    s.input.cancelPrompt();

    // Longer at the front; never so short that notes get lost.
    s.keys("/ P");
    CHECK(promptStart(s.editor, PromptKind::Pickup) == "1");
    s.input.submitPrompt("3/8");
    CHECK(s.violinPart().starts_with("r/8 G4/8 A4/8 | C5/1 | - |"));
    s.keys("/ P");
    s.input.submitPrompt("1/8");
    CHECK(s.input.messageIsError());
    s.input.submitPrompt("1");
    CHECK(s.violinPart().starts_with("G4/8 A4/8 | C5/1 | - |"));
    // New bars go after it, and its notes are not lost when it goes.
    s.keys("Ctrl+Home Ctrl+B / P");
    s.input.submitPrompt("");
    CHECK(s.violinPart().starts_with("r/2 r/4 G4/8 A4/8 | - | C5/1 |"));
    CHECK(problemsIn(s.editor.score()) == "");

    Session other;
    other.keys("/ P");
    other.input.submitPrompt("1.5");
    CHECK(other.editor.score().barInfo[0].length() == Fraction(3, 8));
    other.keys("/ P");
    other.input.submitPrompt("0");
    CHECK(other.editor.score().barCount() == 8);
    CHECK_FALSE(other.editor.score().barInfo[0].pickup);
}

TEST_CASE("A new time signature leaves the pickup bar alone and moves repeats with the music")
{
    Session s;
    s.keys("I 5 C D E F G A B C 7 C Esc / P");
    s.input.submitPrompt("1");
    s.editor.doc.score.barInfo[2].repeatEnd = 2;
    s.keys("Shift+T");
    s.input.submitPrompt("2/4");
    const Score& score = s.editor.score();
    CHECK(score.barInfo[0].length() == Fraction(1, 4));
    CHECK(score.barInfo[0].beats == 2);
    CHECK(score.barInfo[4].repeatEnd == 2);
    CHECK(problemsIn(score) == "");
}

TEST_CASE("A clef change moves the notes on the page and not their pitch")
{
    Session s;
    s.keys("I 5 C D E F Esc H / B");
    const Score& score = s.editor.score();
    CHECK(s.violinPart().starts_with("C5/4 D5/4 E5/4 F5/4 |"));
    CHECK(score.clefAt(0, {0, {1, 4}}) == Clef::Treble);
    CHECK(score.clefAt(0, {0, {1, 2}}) == Clef::Bass);
    CHECK(score.clefAt(0, {5, 0}) == Clef::Bass);
    CHECK(s.editor.describePosition().find("change to bass clef") != std::string::npos);
    s.keys("/ B");
    CHECK(s.input.messageIsError());
    s.keys("L / T"); // the change is over after one note
    CHECK(score.clefAt(0, {5, 0}) == Clef::Treble);
    s.keys("H / T"); // and now there is none
    CHECK(score.bar(0, 0).clefs.empty());

    // Over a selection, and back after it.
    s.keys("Esc W V W W / A Esc");
    CHECK(score.clefAt(0, {1, 0}) == Clef::Alto);
    CHECK(score.clefAt(0, {2, {1, 2}}) == Clef::Alto);
    CHECK(score.clefAt(0, {3, 0}) == Clef::Treble);
    CHECK(score.clefAt(1, {3, 0}) == Clef::Alto); // the viola has its own
    CHECK(problemsIn(score) == "");
    // The first note of all is near the middle line of the new clef.
    Session other;
    other.keys("/ B I C");
    CHECK(other.violinPart().starts_with("C3/4"));
}

TEST_CASE("Clef changes are drawn, before the barline too")
{
    Session s;
    s.keys("I 5 C D E F G A B C Esc H H / B Esc Ctrl+Home W W / T");
    const Layout l = layoutScore(s.editor.score(), 150);
    const auto small = std::ranges::count_if(l.glyphs, [](const Glyph& g) { return g.scale < 1 && (g.symbol == 0xE050 || g.symbol == 0xE062); });
    CHECK(small == 2);
    const auto treble = std::ranges::find_if(l.glyphs, [](const Glyph& g) { return g.scale < 1 && g.symbol == 0xE050; });
    CHECK(treble->at.x < l.barEnd[1]);
    CHECK(treble->at.x > l.slotAt(0, {1, {3, 4}})->x + 1);
    // B5 is a space above the staff with a treble clef, and far above it with a bass clef.
    CHECK(l.slotAt(0, {1, {1, 2}})->lowest == Approx(-7.5));
}

TEST_CASE("Grace notes are typed as note names")
{
    Session s;
    s.keys("I 5 D F Esc ; G");
    REQUIRE(s.input.prompt() == PromptKind::Graces);
    s.input.submitPrompt("H");
    CHECK(s.input.messageIsError());
    s.input.submitPrompt("D E");
    CHECK(s.violinPart().starts_with("D5/4 <D5 E5>F5/4 r/2 |"));
    CHECK(promptStart(s.editor, PromptKind::Graces) == "D5 E5");
    CHECK(s.editor.describePosition().find("grace notes D5 E5") != std::string::npos);
    const Event& event = *s.editor.currentEvent();
    CHECK(event.graces[0].value == NoteValue::Sixteenth);
    CHECK_FALSE(event.graces[0].slash);
    s.keys("; G");
    s.input.submitPrompt("f#4+A4");
    CHECK(s.violinPart().starts_with("D5/4 <F#4+A4>F5/4 r/2 |"));
    CHECK(s.editor.currentEvent()->graces[0].slash);
    s.keys("; H");
    CHECK_FALSE(s.editor.currentEvent()->graces[0].slash);
    CHECK(problemsIn(s.editor.score()) == "");
    // They go along when the note is copied, and get their own IDs.
    s.keys("Y 1 N Ctrl+Right P");
    CHECK(problemsIn(s.editor.score()) == "");
    CHECK(s.violinPart().find("| <F#4+A4>F5/4") != std::string::npos);
    s.keys("; G");
    s.input.submitPrompt("");
    CHECK(s.editor.currentEvent()->graces.empty());
    s.keys("L ; G");
    CHECK(s.input.message() == "There is no note here.");
}

TEST_CASE("The key gives grace notes their accidentals")
{
    Session s;
    s.keys("Shift+K");
    s.input.submitPrompt("D");
    s.keys("I 5 G Esc ; G");
    s.input.submitPrompt("F Fn");
    CHECK(s.violinPart().starts_with("<F#4 F4>G4/4"));
    CHECK(promptStart(s.editor, PromptKind::Graces) == "F#4 Fn4");
    const Layout l = layoutScore(s.editor.score(), 150);
    CHECK(std::ranges::count_if(l.glyphs, [](const Glyph& g) { return g.symbol == 0xE261 && g.scale < 1; }) == 1);
}

TEST_CASE("Grace notes are drawn small, before their note")
{
    Session s;
    s.keys("I 5 D F Esc ; G");
    s.input.submitPrompt("D E");
    const Layout l = layoutScore(s.editor.score(), 150);
    std::vector<double> small;
    for (const Glyph& g : l.glyphs) {
        if (g.symbol == 0xE0A4 && g.scale < 1)
            small.push_back(g.at.x);
    }
    REQUIRE(small.size() == 2);
    CHECK(small[0] < small[1]);
    CHECK(small[1] + 0.7 < l.slotAt(0, {0, {1, 4}})->x);
    CHECK(small[0] > l.slotAt(0, {0, 0})->x + 1.2);
}

TEST_CASE("Grace notes and ornaments are heard")
{
    Session s;
    s.editor.doc.score.barInfo[0].tempo = 60;
    s.keys("I 5 C G Esc ; G");
    s.input.submitPrompt("F");
    Sequence q = makeSequence(s.editor.score());
    REQUIRE(q.notes.size() == 3);
    CHECK(q.notes[1].key == 65);
    CHECK(q.notes[1].start == Approx(1));
    CHECK(q.notes[2].start == Approx(1.07));
    CHECK(q.notes[2].end == Approx(2));
    s.keys("; H");
    CHECK(makeSequence(s.editor.score()).notes[2].start == Approx(1.5));

    Session o;
    o.editor.doc.score.barInfo[0].tempo = 60;
    o.keys("I 5 E Esc ; N");
    CHECK(keysPlayed(o.editor.score()) == std::vector{77, 76, 74, 76});
    o.keys("; I");
    CHECK(keysPlayed(o.editor.score()) == std::vector{74, 76, 77, 76});
    o.keys("; O");
    CHECK(keysPlayed(o.editor.score()) == std::vector{76, 74, 76});
    o.keys("; P");
    CHECK(keysPlayed(o.editor.score()) == std::vector{76, 77, 76});
    o.keys("; W");
    q = makeSequence(o.editor.score());
    CHECK(q.notes.size() % 2 == 1);
    CHECK(q.notes.size() > 6);
    CHECK(q.notes.back().key == 76);
    CHECK(q.notes.back().end == Approx(1));
    CHECK(o.editor.describePosition().find("trill") != std::string::npos);
    o.keys("; S");
    CHECK(o.editor.currentEvent()->articulations == unsigned(Trill | Staccato));
    o.keys("; W");
    CHECK(o.editor.currentEvent()->articulations == unsigned(Staccato));
}

TEST_CASE("Signs are drawn above the music")
{
    const Score score = barsOf({"|:", "", "1 :|", "2 segno", "to", "fine DCfine", "coda", ""});
    const Layout l = layoutScore(score, 150);
    CHECK(count(l, 0xE047) == 1);
    CHECK(count(l, 0xE048) == 1);
    CHECK(count(l, 0xE1E7) == 4); // the dots of two repeat signs
    std::vector<std::string> texts;
    for (const Label& label : l.labels) {
        texts.push_back(label.text);
        if (label.text == "D.C. al Fine")
            CHECK(label.at.y < l.systems[0].top - 1);
    }
    for (const char* text : {"1.", "2.", "To Coda", "Fine", "D.C. al Fine"})
        CHECK(std::ranges::count(texts, text) == 1);
    for (const System& system : l.systems)
        CHECK(system.highest < system.top - 2);
}

TEST_CASE("A part does not hide signs in its long rests")
{
    Score score = barsOf({"", "", "", "|:", "", "", ":|", "", "", ""});
    const Layout l = layoutPages(score, {120, 200, true, "Violin"});
    const auto digits = [&](char32_t digit) { return count(l, digit); };
    CHECK(count(l, 0xE1E7) == 4);
    CHECK(digits(0xE083) == 2); // 3 bars, 4 bars, 3 bars
    CHECK(digits(0xE084) == 3); // and the time signature
}

TEST_CASE("Everything new survives saving")
{
    Score score = barsOf({"|: segno", "1, 2 :|3", "3 to fine DScoda", "coda"});
    score = writeEvent(score, 0, 0, {1, 0}, {1, 4}, {{{4, 0, 5}}});
    score = withGraces(score, 0, 0, {1, 0}, {{{{0, Pitch{3, 1, 5}}}, NoteValue::Eighth, true}});
    score = mapNotes(score, {0, {1, 0}, {2, 0}}, [](Event& e, int, Moment) { e.articulations = InvertedTurn | Fermata; });
    score = withClef(score, 0, {1, {1, 4}}, std::nullopt, Clef::Tenor);
    score = withPickup(score, {3, 8}).value();
    const Score read = readScore(writeScore(score));
    CHECK(read.barInfo == score.barInfo);
    CHECK(read.bar(0, 2).clefs == score.bar(0, 2).clefs);
    CHECK(describeStaff(read, 0) == describeStaff(score, 0));
    CHECK(eventAt(read, 0, 0, {2, 0})->graces[0].slash);
    CHECK(eventAt(read, 0, 0, {2, 0})->articulations == unsigned(InvertedTurn | Fermata));
}
