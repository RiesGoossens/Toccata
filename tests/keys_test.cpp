#include "helpers.h"
#include "input/keysettings.h"

#include <catch2/catch_test_macros.hpp>
#include <random>
#include <set>

using namespace toccata;

namespace {

KeyMap mapNamed(const std::string& id) { return KeyMap::fromJson(readFile(TOCCATA_RESOURCES "/keymaps/" + id + ".json")); }

KeySettings allPresets()
{
    return KeySettings({{"default", "Toccata", mapNamed("default")},
                        {"musescore", "Like MuseScore", mapNamed("musescore")},
                        {"sibelius", "Like Sibelius", mapNamed("sibelius")}});
}

int action(const std::string& mode, const std::string& command, const Args& args = {})
{
    const int found = findAction(mode, command, args);
    REQUIRE(found >= 0);
    return found;
}

bool meet(const std::string& a, const std::string& b)
{
    const auto playing = [](const std::string& m) { return m == "write" || m == "edit"; };
    return a == b || (a == "any" && playing(b)) || (b == "any" && playing(a));
}

// Pairs of keys that get in each other's way.
std::string clashes(const KeyMap& map)
{
    std::string out;
    const std::vector<Binding>& all = map.all();
    for (size_t i = 0; i < all.size(); ++i) {
        for (size_t j = i + 1; j < all.size(); ++j) {
            if (meet(all[i].what().mode, all[j].what().mode) && keysClash(all[i].keys, all[j].keys))
                out += all[i].keys + " (" + all[i].what().title + ") and " + all[j].keys + " (" + all[j].what().title + "); ";
        }
    }
    return out;
}

std::set<std::string> asSet(const KeyMap& map)
{
    std::set<std::string> out;
    for (const Binding& b : map.all())
        out.insert(std::to_string(b.action) + " " + b.keys);
    return out;
}

} // namespace

TEST_CASE("Every command can be found, and every action names a real command")
{
    CommandRegistry commands;
    std::set<std::string> used;
    for (const Action& a : allActions()) {
        INFO(a.mode << " " << a.title);
        CHECK((a.mode == "target" || commands.find(a.command) != nullptr));
        CHECK(findAction(a.mode, a.command, a.args) == int(&a - allActions().data())); // listed once
        used.insert(a.command);
    }
    for (const Command& c : commands.all()) {
        INFO(c.id);
        // These need a place, which only the mouse gives. There are other commands that do the same by keyboard.
        CHECK((used.contains(c.id) || c.id == "cursor.place" || c.id == "note.place" || c.id == "mark.select" || c.id == "mark.place"));
    }
}

TEST_CASE("In every preset keys never clash and nothing essential lacks a key")
{
    const KeyMap standard = mapNamed("default");
    for (const char* id : {"default", "musescore", "sibelius"}) {
        INFO(id);
        const KeyMap map = mapNamed(id);
        CHECK(clashes(map) == "");
        std::set<std::string> titles;
        for (const Binding& b : map.all()) {
            INFO(b.keys << " " << b.what().title);
            CHECK((b.keys == "Esc" || KeySettings::problemWith(b.action, b.keys) == ""));
            titles.insert(b.what().title);
        }
        std::string missing;
        for (const Binding& b : standard.all()) {
            if (!titles.contains(b.what().title))
                missing += b.what().title + "; ";
        }
        CHECK(missing == "");
    }
}

TEST_CASE("The same melody can be written with each preset")
{
    const std::pair<const char*, const char*> presets[] = {
        {"default", "I 5 C D 4 E . F 3 G Esc"}, {"musescore", "N 5 C D 4 E . F 3 G N"}, {"sibelius", "N 4 C D 3 E . F 2 G N"}};
    for (const auto& [id, keys] : presets) {
        INFO(id);
        Session s;
        s.input.setKeymap(mapNamed(id));
        s.keys(keys);
        CHECK(s.input.message() == "");
        CHECK(s.violinPart().starts_with("C5/4 D5/4 E5/8 F5/8. G5/16"));
        CHECK(s.editor.mode == Mode::Edit);
    }
}

TEST_CASE("Rebinding takes a key away where it clashes, and reset gives it back")
{
    KeySettings settings = allPresets();
    const int goTo = action("edit", "cursor.goto");
    const int repeat = action("edit", "music.repeat");
    REQUIRE(settings.conflicts(goTo, "R").size() == 1);
    CHECK(settings.conflicts(goTo, "R")[0].action == repeat);
    CHECK(settings.conflicts(goTo, "X").empty());

    CHECK(settings.assign(goTo, "G", "R").size() == 1);
    CHECK(settings.keysOf(goTo) == std::vector<std::string>{"R"});
    CHECK(settings.keysOf(repeat).empty());
    CHECK(settings.isChanged(goTo));
    CHECK(settings.isChanged(repeat));
    CHECK(clashes(settings.keys()) == "");

    CHECK(settings.reset(repeat).size() == 1); // takes R back
    CHECK(settings.keysOf(repeat) == std::vector<std::string>{"R"});
    CHECK(settings.keysOf(goTo).empty());
    settings.reset(goTo);
    CHECK_FALSE(settings.hasChanges());
    CHECK(asSet(settings.keys()) == asSet(mapNamed("default")));
}

TEST_CASE("A key also clashes with sequences that it starts, and with keys for both modes")
{
    KeySettings settings = allPresets();
    CHECK(settings.conflicts(action("edit", "cursor.goto"), "Q").size() == 8);   // Q 2 to Q 7, Q . and Q T
    CHECK(settings.conflicts(action("edit", "cursor.goto"), "R 1").size() == 1); // R alone acts at once
    CHECK(settings.conflicts(action("write", "note.rest"), "Space").size() == 1);
    CHECK(settings.conflicts(action("any", "play.toggle"), "R").size() == 2);    // the rest, and repeat
    CHECK(settings.conflicts(action("write", "note.rest"), "G").size() == 1);    // the note, not "go to" in edit mode
    CHECK(settings.conflicts(action("pad2", "edit.undo"), "Num7").size() == 1);  // only on its own page
}

TEST_CASE("Keys can be added, replaced and removed one by one")
{
    KeySettings settings = allPresets();
    const int quarter = action("write", "input.duration", {{"value", "quarter"}});
    REQUIRE(settings.keysOf(quarter) == std::vector<std::string>{"5", "Num5"});
    settings.assign(quarter, "", "Q");
    settings.assign(quarter, "5", "8");
    CHECK(settings.keysOf(quarter) == std::vector<std::string>{"8", "Num5", "Q"});
    settings.remove(quarter, "Num5");
    settings.remove(quarter, "Q");
    settings.assign(quarter, "8", "5");
    settings.assign(quarter, "", "Num5");
    CHECK_FALSE(settings.isChanged(quarter)); // the same as before again
}

TEST_CASE("Esc always leads out")
{
    KeySettings settings = allPresets();
    const int leave = action("write", "mode.edit");
    CHECK(KeySettings::problemWith(action("edit", "cursor.goto"), "Esc") != "");
    settings.remove(leave, "Esc");
    settings.assign(leave, "Esc", "X");
    CHECK(settings.keysOf(leave) == std::vector<std::string>{"Esc", "X"});
}

TEST_CASE("Keys that cannot work are refused")
{
    CHECK(KeySettings::problemWith(action("target", "target", {{"value", "note"}}), "4") != "");
    CHECK(KeySettings::problemWith(action("target", "target", {{"value", "note"}}), "Q N") != "");
    CHECK(KeySettings::problemWith(action("pad2", "edit.undo"), "A") != "");
    CHECK(KeySettings::problemWith(action("pad2", "edit.undo"), "Num*") == "");
    for (const char* good : {"A", "Shift+A", "Ctrl+Alt+Shift+F12", "Ctrl++", "+", "Num+", "Ctrl+Num-", "NumEnter", "~", "'", "Shift+Up"}) {
        INFO(good);
        CHECK(isKeyName(good));
    }
    for (const char* bad : {"", "a", "Shift+=", "Shift+Num5", "Shift+Ctrl+A", "F13", "Fx", "Num", "Numx", "Ctrl+", "Hello", "Q 5"}) {
        INFO(bad);
        CHECK_FALSE(isKeyName(bad));
    }
}

TEST_CASE("Any series of key changes stays free of clashes and survives saving")
{
    std::mt19937 random(20261229);
    const auto pick = [&](size_t n) { return int(random() % n); };
    const std::vector<std::string> keys = {"A", "G", "R", "Q", "Q 5", "X", "X Y", "X Y Z", "Ctrl+K", "Space", "Num5", "Num+", "Ctrl+Num0",
                                           "Shift+A", "F5", "1", "-", "Up", "Ctrl+Shift+Left", "Enter"};
    for (int round = 0; round < 60; ++round) {
        KeySettings settings = allPresets();
        settings.choosePreset(settings.presets()[size_t(pick(3))].id);
        for (int step = 0; step < 25; ++step) {
            const int a = pick(allActions().size());
            const std::vector<std::string> now = settings.keysOf(a);
            const std::string own = now.empty() ? "" : now[size_t(pick(now.size()))];
            const std::string& wanted = keys[size_t(pick(keys.size()))];
            switch (pick(5)) {
            case 0: settings.remove(a, own); break;
            case 1: settings.reset(a); break;
            default:
                if (KeySettings::problemWith(a, wanted).empty()) {
                    settings.assign(a, own, wanted);
                    const auto after = settings.keysOf(a);
                    REQUIRE(std::ranges::find(after, wanted) != after.end());
                }
            }
        }
        REQUIRE(clashes(settings.keys()) == "");
        REQUIRE(settings.keysOf(action("write", "mode.edit")).size() >= 1);
        KeySettings again = allPresets();
        REQUIRE(again.fromJson(settings.toJson()) == 0);
        REQUIRE(asSet(again.keys()) == asSet(settings.keys()));
        REQUIRE(again.toJson() == settings.toJson());
    }
}

TEST_CASE("A wrong key file changes nothing and says why")
{
    KeySettings settings = allPresets();
    settings.assign(action("edit", "cursor.goto"), "G", "X");
    const std::string before = settings.toJson();
    const auto file = [](const std::string& changes) {
        return R"({"format":"toccata-keys","version":1,"preset":"default","changes":[)" + changes + "]}";
    };
    const std::string goTo = R"({"mode":"edit","command":"cursor.goto","keys":)";
    for (const std::string& bad : {std::string("{"), std::string("[]"), std::string("null"), std::string(R"({"bindings":[]})"),
                                   std::string(R"({"format":"toccata-keys","version":2,"preset":"default","changes":[]})"),
                                   std::string(R"({"format":"toccata-keys","version":1,"preset":"nope","changes":[]})"),
                                   file(goTo + R"(["Hello"]})"), file(goTo + R"(["Esc"]})"), file(goTo + R"(["X","X Y"]})"), file(goTo + "5}"),
                                   file(goTo + R"(["X"]},{"mode":"any","command":"edit.undo","keys":["X"]})")}) {
        INFO(bad);
        CHECK_THROWS_AS(settings.fromJson(bad), std::runtime_error);
        CHECK(settings.toJson() == before);
    }
    // Actions from another version are skipped, and Esc cannot be lost.
    CHECK(settings.fromJson(file(R"({"mode":"edit","command":"future.thing","keys":["X"]},{"mode":"write","command":"mode.edit","keys":[]})")) == 1);
    CHECK(settings.keysOf(action("write", "mode.edit")) == std::vector<std::string>{"Esc"});
    // A user's key wins over one that the preset has.
    settings.fromJson(file(goTo + R"(["R"]})"));
    CHECK(settings.keysOf(action("edit", "music.repeat")).empty());
    CHECK(clashes(settings.keys()) == "");
}

TEST_CASE("The hint bar and messages follow the user's keys")
{
    Session s;
    KeySettings settings = allPresets();
    settings.assign(action("edit", "music.repeat"), "R", "X");
    settings.assign(action("target", "target", {{"value", "bar"}}), "M", "B");
    s.input.setKeymap(settings.keys());
    const auto keysOf = [&](const std::string& label) {
        for (const Hint& h : s.input.hints()) {
            if (h.label == label)
                return h.keys;
        }
        return std::vector<std::string>();
    };
    CHECK(keysOf("Repeat") == std::vector<std::string>{"X"});
    CHECK(keysOf("Length, tie") == std::vector<std::string>{"Q"});
    CHECK(keysOf("Quarter").empty()); // under Q
    s.keys("X");
    CHECK(keysOf("Bars") == std::vector<std::string>{"B"});
    s.keys("M");
    CHECK(s.input.messageIsError());
    CHECK(s.input.message().find("N, B, A") != std::string::npos);
    s.keys("I 7 C Esc X 1 B");
    CHECK(s.violinPart().starts_with("C5/1 | C5/1"));
}

TEST_CASE("The second Keypad page moves around")
{
    Session s;
    s.keys("I 7 C D Esc");
    s.input.setKeypadPage(2);
    s.keys("Num8");
    CHECK(s.violinPart().starts_with("C5/1 | E5/1"));
    s.keys("Num4 Num9");
    CHECK(s.violinPart().starts_with("C6/1 | E5/1"));
    s.keys("NumEnter 5"); // other keys do what they always do
    CHECK(s.violinPart().starts_with("C5/1 | E5/1"));
    s.input.setKeypadPage(1);
    s.keys("Num5");
    CHECK(s.violinPart().starts_with("C5/4"));
}

TEST_CASE("Only movement repeats while a key is held, also after rebinding")
{
    Session s;
    CHECK(s.input.mayRepeat("L"));
    CHECK(s.input.mayRepeat("Up"));
    CHECK_FALSE(s.input.mayRepeat("R"));
    KeySettings settings = allPresets();
    settings.assign(action("edit", "cursor.note", {{"by", "1"}}), "L", "R");
    s.input.setKeymap(settings.keys());
    CHECK(s.input.mayRepeat("R"));
    CHECK_FALSE(s.input.mayRepeat("L"));
    s.keys("I");
    CHECK_FALSE(s.input.mayRepeat("C"));
}

TEST_CASE("Commands are found by name, by part of a word and by other names")
{
    const auto score = [](const char* mode, const char* command, const Args& args, const char* text) {
        return searchScore(allActions()[size_t(findAction(mode, command, args))], text);
    };
    CHECK(score("edit", "music.transpose", {}, "tran") == 0);
    CHECK(score("write", "input.duration", {{"value", "eighth"}}, "quaver"));
    CHECK(score("any", "app.keys", {}, "sibelius"));
    CHECK(score("edit", "music.send", {}, "instrument send"));
    CHECK_FALSE(score("edit", "music.send", {}, "send zebra"));
    CHECK(*score("edit", "music.repeat", {}, "rep") < *score("edit", "music.send", {}, "copy"));
}

TEST_CASE("A bar can be added at the end")
{
    Session s;
    s.keys("I 7 C Esc");
    const int bars = s.editor.score().barCount();
    s.commands.execute(s.editor, "bars.append");
    CHECK(s.editor.score().barCount() == bars + 1);
    CHECK(problemsIn(s.editor.score()) == "");
    s.keys("Ctrl+Z");
    CHECK(s.editor.score().barCount() == bars);
}
