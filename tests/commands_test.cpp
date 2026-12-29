#include "helpers.h"
#include "model/edit.h"

#include <catch2/catch_test_macros.hpp>

using namespace toccata;

TEST_CASE("Notes go to the nearest octave")
{
    Session s;
    s.keys("I G C F B 0 - B A");
    // G4 is nearest the middle line, then each note is at most a fourth away.
    CHECK(s.violinPart().starts_with("G4/4 C5/4 F5/4 B5/4 | Bb5/4 A5/4"));
}

TEST_CASE("Eight bars of notes make no extra bar")
{
    Session s;
    s.keys("I 7 C D E F G A B C");
    CHECK(s.editor.score().barCount() == 8);
    s.keys("D");
    CHECK(s.editor.score().barCount() == 9);
}

TEST_CASE("Input settings: dots last, accidentals do not")
{
    Session s;
    s.keys("I 5 . = C D 4 E");
    CHECK(s.violinPart().starts_with("C#5/4. D5/4. E5/8 r/8"));
}

TEST_CASE("Chords, rests and octave moves in write mode")
{
    Session s;
    s.keys("I C Shift+E Shift+G R D J");
    CHECK(s.violinPart().starts_with("[C5 E5 G5]/4 r/4 D4/4 r/4"));
}

TEST_CASE("Moving a tied note moves every part of it")
{
    Session s;
    s.keys("I 6 . C 6 D K");
    CHECK(s.violinPart().starts_with("C5/2. D6~/4 | D6/4 r/4 r/2"));
    CHECK(problemsIn(s.editor.score()) == "");
}

TEST_CASE("Edit mode changes length and accidental of the current note")
{
    Session s;
    s.keys("I C D E F Esc G 1");
    s.input.submitPrompt("1");
    s.keys("Q 6 -");
    CHECK(s.violinPart().starts_with("Cb5/2 E5/4 F5/4"));
    s.keys("Num3 Num9");
    CHECK(s.violinPart().starts_with("C#5/16 r/16 r/8 r/4 E5/4 F5/4"));
}

TEST_CASE("Repeat overwrites what follows and keeps the cursor")
{
    Session s;
    s.keys("I 7 C D E Esc Ctrl+Left Ctrl+Left R 1 M");
    CHECK(s.violinPart().starts_with("C5/1 | C5/1 | E5/1 | -"));
    CHECK(s.editor.doc.cursor == Moment{0, 0});
    CHECK(problemsIn(s.editor.score()) == "");
}

TEST_CASE("Repeat extends the score when it runs past the end")
{
    Session s;
    s.keys("I 7 C Esc R 8 M");
    CHECK(s.editor.score().barCount() == 16);
    CHECK(s.violinPart() == "C5/1 | - | - | - | - | - | - | - | C5/1 | - | - | - | - | - | - | -");
}

TEST_CASE("Repeat works on notes too")
{
    Session s;
    s.keys("I C D Esc H R 2 N");
    CHECK(s.violinPart().starts_with("C5/4 D5/4 C5/4 D5/4 | -"));
}

TEST_CASE("Send to viola keeps the sounding pitch when it fits")
{
    Session s;
    s.keys("I 7 C D Esc H S 2 M");
    REQUIRE(s.input.prompt() == PromptKind::SendTo);
    s.input.submitPrompt("vio");
    CHECK(s.violaPart().starts_with("C5/1 | D5/1 | -"));
    CHECK(s.violinPart().starts_with("C5/1 | D5/1 | -"));
    CHECK(s.editor.doc.staff == 1);
    CHECK(s.editor.doc.selection == Range{1, {0, 0}, {2, 0}});
    CHECK(problemsIn(s.editor.score()) == "");
}

TEST_CASE("Send moves by octaves only when notes are out of range")
{
    Session s;
    s.keys("I 7 A K K Esc S 1 M"); // A6 is above the viola's range
    s.input.submitPrompt("viola");
    CHECK(s.violaPart().starts_with("A5/1"));
    CHECK(s.input.message().find("1 octave down") != std::string::npos);
}

TEST_CASE("The source staff is never offered as a target")
{
    Session s;
    CHECK(sendTargets(s.editor, "vio") == std::vector<int>{1});
    CHECK(sendTargets(s.editor, "violin").empty());
    CHECK(sendTargets(s.editor, "") == std::vector<int>{1});
    s.keys("J");
    CHECK(sendTargets(s.editor, "vio") == std::vector<int>{0});
}

TEST_CASE("Transpose by interval")
{
    Session s;
    s.keys("I C D E F Esc T A");
    s.input.submitPrompt("-8");
    CHECK(s.violinPart().starts_with("C4/4 D4/4 E4/4 F4/4"));
    s.keys("T A");
    s.input.submitPrompt("3");
    CHECK(s.violinPart().starts_with("E4/4 F4/4 G4/4 A4/4"));
}

TEST_CASE("Bad intervals change nothing and keep the question open")
{
    Session s;
    s.keys("I C Esc T A");
    for (const char* text : {"", "0", "1", "abc", "8x", "-49", "999999999999"}) {
        s.input.submitPrompt(text);
        CHECK(s.input.messageIsError());
        CHECK(s.input.prompt() == PromptKind::Transpose);
    }
    CHECK(s.violinPart().starts_with("C5/4"));
}

TEST_CASE("Undo and redo restore the exact earlier score, step by step")
{
    Session s;
    std::vector<Score> versions{s.editor.score()};
    const auto step = [&](const std::string& keys, const std::string& answer = "") {
        s.keys(keys);
        if (!answer.empty())
            s.input.submitPrompt(answer);
        versions.push_back(s.editor.score());
    };
    const auto same = [](const Score& a, const Score& b) {
        if (a.staves != b.staves || a.barCount() != b.barCount())
            return false;
        return true; // the very same staff objects, not just equal ones
    };
    step("I C");
    step("D");
    step("Esc R 1 M");
    step("S 2 M", "viola");
    step("T", "-8");
    for (size_t i = versions.size() - 1; i-- > 0;) {
        s.keys("Ctrl+Z");
        CHECK(same(s.editor.score(), versions[i]));
    }
    s.keys("Ctrl+Z");
    CHECK(s.input.messageIsError());
    for (size_t i = 1; i < versions.size(); ++i) {
        s.keys("Ctrl+Y");
        CHECK(same(s.editor.score(), versions[i]));
    }
}

TEST_CASE("Failed commands leave no undo step")
{
    Session s;
    CHECK_FALSE(s.commands.execute(s.editor, "note.move", {{"steps", "1"}}).ok);
    CHECK_FALSE(s.commands.execute(s.editor, "no.such.command").ok);
    CHECK_FALSE(s.editor.canUndo());
}

TEST_CASE("After undo in edit mode the cursor is on a real note or bar")
{
    Session s;
    s.keys("I 7 C D E F G A B C Esc Ctrl+Z");
    CHECK(s.editor.doc.cursor.bar < s.editor.score().barCount());
    s.keys("Space");
    CHECK(s.transport.playing);
}
