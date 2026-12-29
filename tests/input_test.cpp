#include "helpers.h"
#include "platform/keys.h"

#include <QKeyEvent>
#include <catch2/catch_test_macros.hpp>

using namespace toccata;

TEST_CASE("Every binding in the default key map names a real command")
{
    Session s;
    const KeyMap map = KeyMap::fromJson(readFile(TOCCATA_RESOURCES "/keymaps/default.json"));
    for (const Binding& b : map.all()) {
        INFO(b.mode << " " << b.keys);
        CHECK((b.mode == "target" || s.commands.find(b.command) != nullptr));
        CHECK(b.keys.find("Shift+Num") == std::string::npos);
    }
}

TEST_CASE("A broken key map gives a readable error")
{
    CHECK_THROWS_AS(KeyMap::fromJson("{"), std::runtime_error);
    CHECK_THROWS_AS(KeyMap::fromJson(R"({"bindings":[{"mode":"wrong","keys":"A","command":"x"}]})"), std::runtime_error);
    CHECK_THROWS_AS(KeyMap::fromJson(R"({"bindings":[{"mode":"edit","keys":"A","command":"x"},
                                                     {"mode":"edit","keys":"A","command":"y"}]})"), std::runtime_error);
}

TEST_CASE("Counts can contain zero but not start with it")
{
    Session s;
    s.keys("I 7 C Esc R 1 0");
    CHECK(s.input.pendingText() == "R 10");
    s.keys("M");
    CHECK(s.editor.score().barCount() == 16); // 8 bars exist, so 8 are repeated
    s.keys("R 0");
    CHECK(s.input.messageIsError());
    CHECK(s.input.pendingText() == "");
}

TEST_CASE("Esc cancels a half-typed action")
{
    Session s;
    s.keys("I 7 C Esc");
    const std::string before = s.violinPart();
    s.keys("R 8 Esc M");
    CHECK(s.violinPart() == before);
    s.keys("Q Esc 5");
    CHECK(s.violinPart() == before);
}

TEST_CASE("With a selection, actions run at once")
{
    Session s;
    s.keys("I 7 C Esc S 1 M");
    s.input.submitPrompt("vio");
    s.keys("R");
    CHECK(s.violaPart().starts_with("C5/1 | C5/1 | -"));
    s.keys("T");
    CHECK(s.input.prompt() == PromptKind::Transpose);
}

TEST_CASE("Keys that do nothing say so")
{
    Session s;
    s.keys("I 8");
    CHECK(s.input.messageIsError());
}

TEST_CASE("Number row zero is natural, number pad zero is a rest")
{
    Session s;
    s.keys("I = F 0 F Num0");
    CHECK(s.violinPart().starts_with("F#4/4 F4/4 r/4 r/4"));
    CHECK(s.editor.doc.cursor == Moment{0, {3, 4}});
}

TEST_CASE("Space plays from the selection and stops")
{
    Session s;
    s.keys("I 7 C D Esc Space");
    CHECK(s.transport.playing);
    CHECK(s.transport.from == Moment{1, 0});
    s.keys("Space");
    CHECK_FALSE(s.transport.playing);
}

TEST_CASE("Windows: number pad keys keep their names with Num Lock on or off")
{
    // {Num Lock on, Num Lock off}, same scan code.
    CHECK(keyNameWindows({Qt::Key_0, false, false, false, true, 0x52, 0x60}) == "Num0");
    CHECK(keyNameWindows({Qt::Key_Insert, false, false, false, true, 0x52, 0x2d}) == "Num0");
    CHECK(keyNameWindows({Qt::Key_5, false, false, false, true, 0x4c, 0x65}) == "Num5");
    CHECK(keyNameWindows({Qt::Key_Clear, false, false, false, true, 0x4c, 0x0c}) == "Num5");
    CHECK(keyNameWindows({Qt::Key_Up, false, false, false, false, 0x48, 0x26}) == "Num8");
    CHECK(keyNameWindows({Qt::Key_Enter, false, false, false, true, 0x11c, 0x0d}) == "NumEnter");
}

TEST_CASE("Windows: the separate keys are not number pad keys")
{
    CHECK(keyNameWindows({Qt::Key_0, false, false, false, false, 0x0b, 0x30}) == "0");
    CHECK(keyNameWindows({Qt::Key_Up, false, false, false, false, 0x148, 0x26}) == "Up");
    CHECK(keyNameWindows({Qt::Key_Up, true, false, false, false, 0xe048, 0x26}) == "Ctrl+Up");
    CHECK(keyNameWindows({Qt::Key_Return, false, false, false, false, 0x1c, 0x0d}) == "Enter");
}

TEST_CASE("Windows: a dead key is ignored and does not swallow the next letter")
{
    CHECK(keyNameWindows({Qt::Key_Dead_Acute, false, false, false, false, 0x28, 0xde}) == "");
    CHECK(keyNameWindows({Qt::Key_Ccedilla, false, false, false, false, 0x2e, 'C'}) == "C");
}

TEST_CASE("Linux: number pad and separate keys differ")
{
    CHECK(keyNameLinux({Qt::Key_0, false, false, false, true}) == "Num0");
    CHECK(keyNameLinux({Qt::Key_Insert, false, false, false, true}) == "Num0");
    CHECK(keyNameLinux({Qt::Key_0}) == "0");
    CHECK(keyNameLinux({Qt::Key_Up}) == "Up");
}

TEST_CASE("Shift matters for letters but not for symbols")
{
    CHECK(keyNameLinux({Qt::Key_C, false, false, true}) == "Shift+C");
    CHECK(keyNameLinux({Qt::Key_Equal, false, false, true}) == "="); // Shift+0 on a German keyboard
    CHECK(keyNameLinux({Qt::Key_Shift, false, false, true}) == "");
}
