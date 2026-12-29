// Voices, triplets, markings, lyrics, chord symbols, tempo, transposing instruments and changes to
// the instruments of a score, driven by the keys of the default key map where there are any.
#include "files/scorefile.h"
#include "helpers.h"
#include "layout/layout.h"
#include "model/edit.h"
#include "model/notation.h"
#include "random_edits.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <set>

using namespace toccata;

namespace {

int glyphs(const Layout& l, char32_t symbol) { return int(std::ranges::count(l.glyphs, symbol, &Glyph::symbol)); }
bool hasLabel(const Layout& l, const std::string& text) { return std::ranges::count(l.labels, text, &Label::text) > 0; }

struct Real : Other {
    using Other::Other;
    void answer(const std::string& keyNames, const std::string& text)
    {
        keys(keyNames);
        REQUIRE(input.prompt() != PromptKind::None);
        input.submitPrompt(text);
    }
    const Score& score() const { return editor.score(); }
    std::string voice(int staff, int v) const { return describeStaff(score(), staff, v - 1); }
    const Event& event(int bar, size_t index, size_t v = 0) const { return score().bar(editor.doc.staff, bar).voices[v].events[index]; }
    Layout layout() const { return layoutScore(score(), 160); }
};

} // namespace

TEST_CASE("Triplets are written, and rests fill them up")
{
    Real s({"violin"}, 2);
    s.keys("I 5 Ctrl+3 C");
    CHECK(s.part(0) == "{C5/4 r/4 r/4} r/2 | -");
    s.keys("D E");
    CHECK(s.part(0) == "{C5/4 D5/4 E5/4} r/2 | -");
    // The setting stays on until it is turned off.
    s.keys("4 F G A Ctrl+3 B");
    CHECK(s.part(0).starts_with("{C5/4 D5/4 E5/4} {F5/8 G5/8 A5/8} B5/8 r/8 | -"));
    CHECK(problemsIn(s.score()) == "");
    s.keys("Ctrl+Z Ctrl+Z");
    CHECK(s.part(0).starts_with("{C5/4 D5/4 E5/4} {F5/8 G5/8 r/8} r/4"));
}

TEST_CASE("Different lengths fit in one triplet")
{
    Real s({"violin"}, 2);
    s.keys("I 4 Ctrl+3 C 5 D");
    CHECK(s.part(0) == "{C5/8 D5/4} r/4 r/2 | -");
}

TEST_CASE("A triplet that does not fit is refused")
{
    Real s({"violin"}, 2);
    s.keys("I 6 C 5 D 7 Ctrl+3 E");
    CHECK(s.input.messageIsError());
    CHECK(s.part(0) == "C5/2 D5/4 r/4 | -");
}

TEST_CASE("Notes become triplets and back")
{
    Real s({"violin"}, 2);
    s.keys("I 5 C D Esc H Ctrl+3");
    CHECK(s.part(0) == "{C5/8 r/8 r/8} D5/4 r/2 | -");
    s.keys("Ctrl+3");
    CHECK(s.part(0) == "C5/4 D5/4 r/2 | -");
}

TEST_CASE("A selection ends with the triplet note it is on")
{
    Real s({"violin"}, 2);
    s.keys("I 5 Ctrl+3 C D E 5 Ctrl+3 F Esc H H Shift+Right");
    REQUIRE(s.editor.doc.selection);
    CHECK(s.editor.doc.selection->start == Moment{0, {1, 6}});
    CHECK(s.editor.doc.selection->end == Moment{0, {1, 2}});
    s.keys("Delete");
    CHECK(s.part(0).starts_with("{C5/4 r/4 r/4} F5/4"));
}

TEST_CASE("Triplets are copied whole")
{
    Real s({"violin"}, 3);
    s.keys("I 5 Ctrl+3 C D E Esc H R 1 N");
    CHECK(problemsIn(s.score()) == "");
    CHECK(s.part(0).starts_with("{C5/4 D5/4 E5/4} {C5/4 D5/4 E5/4} | -"));
    s.keys("Y 1 M W P");
    CHECK(s.part(0).starts_with("{C5/4 D5/4 E5/4} {C5/4 D5/4 E5/4} | {C5/4 D5/4 E5/4} {C5/4 D5/4 E5/4} | -"));
}

TEST_CASE("Voices are written, moved through and removed")
{
    Real s({"violin"}, 2);
    s.keys("I 7 Shift+Up C Esc");
    s.keys("Alt+2 I 5 E F G F Esc");
    CHECK(s.score().bar(0, 0).voices.size() == 2);
    CHECK(s.voice(0, 2).starts_with("E5/4 F5/4 G5/4 F5/4 | -"));
    CHECK(s.editor.describePosition().find("voice 2") != std::string::npos);
    s.keys("H H Alt+1");
    CHECK(s.editor.currentMoment() == Moment{0, 0});
    // Selected notes are those of one voice; bars have all of them.
    s.keys("Alt+2 D 4 N");
    CHECK(s.voice(0, 2).starts_with("-"));
    CHECK(s.voice(0, 1).starts_with("C5/1 | -"));
    s.keys("Ctrl+Z Ctrl+Left D 1 M");
    CHECK(s.voice(0, 1).starts_with("- |"));
    CHECK(s.voice(0, 2).starts_with("-"));
    CHECK(problemsIn(s.score()) == "");
}

TEST_CASE("One voice is copied to another")
{
    Real s({"violin", "viola"}, 2);
    s.keys("I 5 C D E F Esc Ctrl+Left Y 4 N J Alt+2 P");
    CHECK(s.voice(1, 1).starts_with("-"));
    CHECK(s.voice(1, 2).starts_with("C5/4 D5/4 E5/4 F5/4"));
}

TEST_CASE("Two voices are drawn with stems apart")
{
    Real s({"violin"}, 1);
    s.keys("I 5 C D E F Esc Alt+2 G 1");
    s.input.submitPrompt("1");
    s.keys("Alt+2 I 5 C D E F");
    const Layout l = s.layout();
    int up = 0;
    int down = 0;
    for (const Line& line : l.lines) {
        if (line.from.x == line.to.x && std::abs(line.width - 0.12) < 0.001 && std::abs(line.from.y - line.to.y) < 4.5)
            (line.to.y < line.from.y ? up : down) += 1;
    }
    CHECK(up >= 4);
    CHECK(down >= 4);
    CHECK(std::ranges::any_of(l.glyphs, [](const Glyph& g) { return g.symbol == 0xE0A4 && g.tone == 1; }));
    // Notes of both voices can be clicked.
    const Slot* first = l.slotAt(0, {0, 0}, 0);
    const Slot* second = l.slotAt(0, {0, 0}, 1);
    REQUIRE((first && second));
    CHECK(first->voice == 0);
    CHECK(second->voice == 1);
}

TEST_CASE("Seconds in two voices stand side by side, unisons share a place")
{
    const auto heads = [](const char* other) {
        Score s = makeScore({violin()}, 1);
        s = writeEvent(s, 0, 0, {0, 0}, {1, 4}, {{{0, 0, 5}}});
        s = writeEvent(s, 0, 1, {0, 0}, {1, 4}, {{*Pitch::fromName(other)}});
        std::set<double> places;
        for (const Glyph& g : layoutScore(s, 100).glyphs) {
            if (g.symbol == 0xE0A4)
                places.insert(g.at.x);
        }
        return places.size();
    };
    CHECK(heads("C5") == 1);
    CHECK(heads("A4") == 1);
    CHECK(heads("B4") == 2);
    CHECK(heads("D5") == 2);
}

TEST_CASE("A tie over a barline and on inside the bar prints one accidental")
{
    Score s = makeScore({violin()}, 2);
    s = writeEvent(s, 0, 0, {0, {3, 4}}, {7, 8}, {{{0, 1, 5}}}); // a quarter, a half and an eighth
    CHECK(glyphs(layoutScore(s, 100), 0xE262) == 1);
}

TEST_CASE("Slurs while writing and afterwards")
{
    Real s({"violin"}, 2);
    s.keys("I 5 S C D E S F");
    CHECK(s.part(0).starts_with("(C5/4 D5/4 E5/4) F5/4"));
    CHECK(s.layout().ties.size() == 1);
    // Pressed twice without notes in between, nothing happens.
    s.keys("S S G");
    CHECK(s.part(0).find("(G") == std::string::npos);
    // After writing, over a selection, and off again.
    s.keys("Esc Ctrl+Left Ctrl+Left ; L");
    CHECK(s.part(0).starts_with("C5/4 D5/4 E5/4 F5/4"));
    s.keys("; L");
    CHECK(s.part(0).starts_with("(C5/4 D5/4) E5/4 F5/4"));
    s.keys("Shift+Right Shift+Right ; L");
    CHECK(s.part(0).starts_with("(C5/4 D5/4 E5/4) F5/4"));
    s.keys("; L");
    CHECK(s.part(0).starts_with("C5/4 D5/4 E5/4 F5/4"));
    CHECK(problemsIn(s.score()) == "");
}

TEST_CASE("A slur with nothing under one end goes away")
{
    Real s({"violin"}, 2);
    s.keys("I 5 S C D E S Esc 0");
    s.keys("D 1 N");
    CHECK(problemsIn(s.score()) == "");
    CHECK(s.layout().ties.empty());
}

TEST_CASE("Articulations go on the note, the last one written, or the selection")
{
    Real s({"violin"}, 2);
    s.keys("I 5 C ; S D E F");
    CHECK(s.event(0, 0).articulations == Staccato);
    CHECK(s.event(0, 1).articulations == 0);
    s.keys("Esc Shift+Left Shift+Left ; A");
    CHECK(s.event(0, 1).articulations == Accent);
    CHECK(s.event(0, 3).articulations == Accent);
    s.keys("; A");
    CHECK(s.event(0, 2).articulations == 0);
    s.keys("Esc ; F ; T");
    CHECK(s.editor.describePosition().find("fermata") != std::string::npos);
    const Layout l = s.layout();
    CHECK(glyphs(l, 0xE4C0) == 1);
    CHECK(glyphs(l, 0xE4A2) + glyphs(l, 0xE4A3) == 1);
    s.keys("; X");
    CHECK(s.layout().ties.empty());
    CHECK(glyphs(s.layout(), 0xE4C0) == 0);
}

TEST_CASE("Dynamics and hairpins are written, replaced and removed")
{
    Real s({"violin"}, 3);
    s.keys("I 5 C D E F G Esc Ctrl+Left Ctrl+Left ; 3");
    CHECK(glyphs(s.layout(), 0xE520) == 1);
    s.keys("; 6");
    CHECK(glyphs(s.layout(), 0xE520) == 0);
    CHECK(glyphs(s.layout(), 0xE522) == 1);
    s.keys("; 0");
    CHECK(glyphs(s.layout(), 0xE522) == 0);
    s.keys("; C");
    REQUIRE(s.score().bar(0, 0).marks.size() == 1);
    CHECK(s.score().bar(0, 0).marks[0].length == Fraction(1));
    s.keys("; D");
    CHECK(s.score().bar(0, 0).marks[0].kind == Mark::Diminuendo);
    s.keys("; D");
    CHECK(s.score().bar(0, 0).marks.empty());
}

TEST_CASE("Lyrics are typed for many notes at once and corrected")
{
    Real s({"soprano"}, 3);
    s.keys("I 5 C D R E F Esc Ctrl+Left Ctrl+Left");
    s.answer("Ctrl+L", "Glo-ri-a _");
    CHECK(s.event(0, 0).lyric == "Glo-");
    CHECK(s.event(0, 1).lyric == "ri-");
    CHECK(s.event(0, 2).lyric.empty());
    CHECK(s.event(0, 3).lyric == "a");
    CHECK(s.event(1, 0).lyric == "_");
    CHECK(promptStart(s.editor, PromptKind::Lyrics) == "Glo-ri-a _");
    const Layout l = s.layout();
    CHECK(hasLabel(l, "Glo"));
    CHECK(hasLabel(l, "-"));
    s.answer("Ctrl+L", "Glo-ri-a in ex-cel-sis");
    CHECK(s.input.message().find("3 syllables had no note") != std::string::npos);
    s.answer("Ctrl+L", "");
    CHECK(s.event(0, 0).lyric.empty());
    CHECK(s.event(1, 0).lyric.empty());
}

TEST_CASE("Long syllables get room")
{
    Real s({"soprano"}, 1);
    s.keys("I 4 C D E F Esc Ctrl+Left");
    s.answer("Ctrl+L", "Strengths through thoughts straight");
    double end = -1e9;
    for (const Label& label : s.layout().labels) {
        if (label.text == "Strengths" || label.text == "through" || label.text == "thoughts" || label.text == "straight") {
            const double half = double(label.text.size()) * 2 * 0.55 / 2;
            CHECK(label.at.x - half > end);
            end = label.at.x + half;
        }
    }
}

TEST_CASE("Chord symbols are written per beat")
{
    Real s({"violin"}, 4);
    s.answer("Ctrl+Shift+K", "am7 . D7/f# | bbmaj7");
    const auto& marks = s.score().bar(0, 0).marks;
    REQUIRE(marks.size() == 2);
    CHECK(marks[0].text == "Am7");
    CHECK(marks[1].text == "D7/F#");
    CHECK(marks[1].at == Fraction(1, 2));
    CHECK(chordAt(s.score(), 0, {1, 0}) == "Bbmaj7");
    CHECK(hasLabel(s.layout(), "B\u266Dmaj7"));
    CHECK(hasLabel(s.layout(), "D7/F\u266F"));
    s.answer("Ctrl+Shift+K", "");
    CHECK(s.score().bar(0, 0).marks.size() == 1);
    s.keys("Ctrl+Shift+K");
    s.input.submitPrompt("H7");
    CHECK(s.input.messageIsError());
}

TEST_CASE("Tempo changes and rehearsal marks")
{
    Real s({"violin"}, 6);
    s.answer("G", "3");
    s.answer("Shift+M", "Allegro 140");
    CHECK(s.score().tempoAt(1) == 100);
    CHECK(s.score().tempoAt(4) == 140);
    CHECK(promptStart(s.editor, PromptKind::Tempo) == "Allegro 140");
    s.keys("; R W W ; R");
    CHECK(s.score().rehearsalMark(2) == "A");
    CHECK(s.score().rehearsalMark(4) == "B");
    s.answer("G", "a");
    CHECK(s.editor.doc.cursor.bar == 2);
    const Layout l = s.layout();
    CHECK(hasLabel(l, "Allegro"));
    CHECK(hasLabel(l, "= 140"));
    s.answer("Shift+M", "");
    CHECK(s.score().tempoAt(4) == 100);
    s.answer("G", "1");
    s.keys("Shift+M");
    s.input.submitPrompt("");
    CHECK(s.input.messageIsError());
    s.input.submitPrompt("1000");
    CHECK(s.input.messageIsError());
}

TEST_CASE("Transposing instruments show what the player reads")
{
    Real s({"clarinet", "horn", "altosax", "violin"}, 2);
    // Written D on a B flat clarinet sounds C.
    s.keys("I D E Esc"); // the C would be sharp, as in the written key
    CHECK(s.part(0) == "C5/4 D5/4 r/2 | -");
    CHECK(s.editor.describePosition().find("E5") != std::string::npos);
    CHECK(s.score().writtenFifths(0, 0) == 2);
    CHECK(s.score().writtenFifths(1, 0) == 1);
    CHECK(s.score().writtenFifths(2, 0) == 3);
    CHECK(s.score().writtenFifths(3, 0) == 0);
    s.keys("Ctrl+Shift+C");
    CHECK(s.score().writtenFifths(0, 0) == 0);
    CHECK(s.editor.describePosition().find("D5") != std::string::npos);
    CHECK(s.part(0).starts_with("C5/4 D5/4"));
    s.keys("Ctrl+Z");
    CHECK_FALSE(s.score().concertPitch);
}

TEST_CASE("Every written pitch comes back from its sound")
{
    for (const Instrument& instrument : allInstruments()) {
        for (int fifths = -7; fifths <= 7; ++fifths) {
            const Score s = makeScore({instrument}, 1, BarInfo{4, 4, fifths});
            for (int midi = instrument.lowestMidi; midi <= instrument.highestMidi; ++midi) {
                for (int d = 0; d < 70; ++d) {
                    for (int alter = -1; alter <= 1; ++alter) {
                        const Pitch p = Pitch::fromDiatonic(d, alter);
                        if (p.midi() != midi)
                            continue;
                        const Pitch written = s.written(0, 0, p);
                        REQUIRE(std::abs(written.alter) <= 2);
                        REQUIRE(s.sounding(0, 0, written).midi() == midi);
                    }
                }
            }
        }
    }
}

TEST_CASE("Music sent to a transposing instrument keeps its sound")
{
    Real s({"violin", "clarinet"}, 2);
    s.keys("I C D E F Esc S 1 M");
    s.input.submitPrompt("clarinet");
    CHECK(s.part(1).starts_with("C5/4 D5/4 E5/4 F5/4"));
}

TEST_CASE("Transposing to a key")
{
    Real s({"violin"}, 2);
    s.keys("I 5 C E G F Esc Ctrl+Left");
    s.answer("Ctrl+Shift+K", "C");
    s.keys("Ctrl+A T");
    s.input.submitPrompt("D");
    CHECK(s.part(0).starts_with("D5/4 F#5/4 A5/4 G5/4"));
    CHECK(s.score().barInfo[0].fifths == 2);
    CHECK(chordAt(s.score(), 0, {0, 0}) == "D");
    // A few notes alone do not change the key of the bar.
    s.keys("Esc T 1 N");
    s.input.submitPrompt("Eb");
    CHECK(s.score().barInfo[0].fifths == 2);
}

TEST_CASE("Instruments are added, moved and removed")
{
    Real s({"violin", "piano"}, 2);
    s.keys("I 7 C Esc");
    s.answer("Ctrl+I", "viola");
    REQUIRE(s.score().staffCount() == 4);
    CHECK(s.score().staffName(1) == "Viola");
    CHECK(s.editor.doc.staff == 1);
    CHECK(problemsIn(s.score()) == "");
    s.answer("Ctrl+I", "violin");
    CHECK(s.score().staffName(0) == "Violin 1");
    CHECK(s.score().staffName(2) == "Violin 2");
    s.input.run("instrument.move", {{"by", "1"}});
    CHECK(s.score().staffName(4) == "Violin 2");
    CHECK(s.editor.doc.staff == 4);
    s.keys("Ctrl+Shift+I");
    CHECK(s.score().staffCount() == 4);
    CHECK(s.score().staffName(0) == "Violin");
    // Both staves of the piano go together.
    s.answer("G", "piano");
    s.keys("Ctrl+Shift+I");
    CHECK(s.score().staffCount() == 2);
    s.keys("Ctrl+Shift+I Ctrl+Shift+I");
    CHECK(s.score().staffCount() == 1);
    CHECK(s.input.messageIsError());
    s.keys("Ctrl+Z Ctrl+Z Ctrl+Z Ctrl+Z Ctrl+Z Ctrl+Z");
    CHECK(s.score().staffCount() == 3);
    CHECK(s.part(0).starts_with("C5/1"));
}

TEST_CASE("Notes out of range are marked and found")
{
    Real s({"violin", "viola"}, 2);
    s.keys("J I C Esc");
    CHECK(s.editor.describePosition().find("too") == std::string::npos);
    s.keys("Ctrl+Down Ctrl+Down");
    CHECK(s.editor.describePosition().find("too low for Viola") != std::string::npos);
    const Layout l = s.layout();
    CHECK(std::ranges::count(l.glyphs, warningTone, &Glyph::tone) == 1);
    s.keys("K Ctrl+Right");
    s.input.run("range.next", {});
    CHECK(s.editor.doc.staff == 1);
    CHECK(s.editor.doc.cursor == Moment{0, 0});
}

TEST_CASE("Files of the first version still open")
{
    const Score s = readScore(readFile(TOCCATA_RESOURCES "/../tests/data/version1.toccata"));
    CHECK(problemsIn(s) == "");
    CHECK(s.tempoAt(0) == 90);
    CHECK(s.staves[0]->instrument.name == "Double Bass");
    CHECK(s.written(0, 0, {1, 0, 2}).name() == "D3");
    CHECK(describeStaff(s, 0).starts_with("D2/4 "));
}

TEST_CASE("Selecting back from the end of a full score stays inside it")
{
    Real s({"violin"}, 2);
    s.keys("I 7 C D Shift+Left");
    REQUIRE(s.editor.doc.selection);
    CHECK(s.editor.doc.selection->end == Moment{2, 0});
    s.keys("Ctrl+Delete");
    CHECK(problemsIn(s.score()) == "");
    CHECK(s.part(0) == "C5/1");
}

TEST_CASE("Random keys in every preset keep the score sound")
{
    const std::vector<std::string> answers = {"3", "viola", "clar", "Glo-ri-a _ in", "Am . D7 | G", "Allegro 120", "D",
                                              "-8", "6/8", "", "xx", "piano", "F#m", "1"};
    for (const char* name : {"default", "musescore", "sibelius"}) {
        const KeyMap map = KeyMap::fromJson(readFile(std::string(TOCCATA_RESOURCES "/keymaps/") + name + ".json"));
        for (unsigned seed = 0; seed < 6; ++seed) {
            std::mt19937 random(seed);
            const auto pick = [&](size_t n) { return size_t(random() % n); };
            Session s;
            InputEngine input{s.editor, s.commands, map};
            for (int step = 0; step < 1200; ++step) {
                std::string did;
                if (input.prompt() != PromptKind::None) {
                    did = answers[pick(answers.size())];
                    input.submitPrompt(did);
                    if (input.prompt() != PromptKind::None)
                        input.cancelPrompt();
                } else {
                    did = map.all()[pick(map.all().size())].keys;
                    std::stringstream in(did);
                    for (std::string key; in >> key;)
                        input.press(key);
                }
                INFO(name << ", seed " << seed << ", step " << step << ": " << did);
                const Score& score = s.editor.score();
                REQUIRE(problemsIn(score) == "");
                REQUIRE(withoutBrokenTies(score).staves == score.staves);
                REQUIRE(s.editor.doc.staff < score.staffCount());
                REQUIRE_FALSE(s.editor.describePosition().empty());
                if (step % 20 == 0) {
                    const std::string text = writeScore(score);
                    REQUIRE(writeScore(readScore(text)) == text);
                    layoutScore(score, 100);
                }
                if (score.barCount() > 60 || score.staffCount() > 12)
                    s.editor.open(makeScore({violin(), viola()}, 6));
            }
        }
    }
}

TEST_CASE("Random scores with everything in them can be drawn")
{
    for (unsigned seed = 11; seed <= 13; ++seed) {
        RandomEdits random(seed);
        for (int i = 0; i < 700; ++i) {
            random.step();
            if (i % 5)
                continue;
            INFO("seed " << seed << ", step " << i);
            const Layout l = layoutScore(random.score, 90);
            for (const Glyph& g : l.glyphs)
                REQUIRE((std::isfinite(g.at.x) && std::isfinite(g.at.y) && g.at.x > -5 && g.at.x < 100));
            for (const Tie& t : l.ties)
                REQUIRE((t.to.x > t.from.x - 1 && std::isfinite(t.height)));
            for (size_t system = 1; system < l.systems.size(); ++system)
                REQUIRE(l.systems[system].highest >= l.systems[system - 1].lowest - 0.001);
        }
    }
}
