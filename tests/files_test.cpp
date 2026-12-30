#include "files/scorefile.h"
#include "helpers.h"
#include "model/edit.h"
#include "model/instruments.h"
#include "random_edits.h"

#include <catch2/catch_test_macros.hpp>

using namespace toccata;

namespace {
std::string errorFor(const std::string& text)
{
    try {
        readScore(text);
        return "";
    } catch (const FileError& e) {
        return e.what();
    }
}
std::string replaced(std::string text, const std::string& what, const std::string& with)
{
    const size_t at = text.find(what);
    REQUIRE(at != std::string::npos);
    return text.replace(at, what.size(), with);
}
Score sample()
{
    Session s;
    s.keys("I = C D 6 . E 4 F Shift+A T R");
    Score score = s.editor.score();
    score.title = "\"Quoted\" \xc3\xa9t\xc3\xa9";
    score.composer = "A. Composer";
    return score;
}
}

TEST_CASE("Saving and opening gives back exactly the same score")
{
    RandomEdits random(7);
    for (int i = 0; i < 1500; ++i) {
        random.step();
        if (i % 10)
            continue;
        const std::string text = writeScore(random.score);
        const Score read = readScore(text);
        REQUIRE(writeScore(read) == text);
        REQUIRE(problemsIn(read) == "");
        REQUIRE(read.barInfo == random.score.barInfo);
        for (int staff = 0; staff < read.staffCount(); ++staff) {
            REQUIRE(describeStaff(read, staff) == describeStaff(random.score, staff));
            for (int bar = 0; bar < read.barCount(); ++bar)
                REQUIRE(read.bar(staff, bar).clefs == random.score.bar(staff, bar).clefs);
            REQUIRE(read.staves[staff]->instrument == random.score.staves[staff]->instrument);
        }
    }
}

TEST_CASE("Title and composer keep every character")
{
    const Score read = readScore(writeScore(sample()));
    CHECK(read.title == sample().title);
    CHECK(read.composer == "A. Composer");
}

TEST_CASE("A file that was cut off anywhere is refused")
{
    const std::string text = writeScore(sample());
    for (size_t length = 0; length + 2 < text.size(); length += 7)
        REQUIRE(errorFor(text.substr(0, length)) != "");
}

TEST_CASE("Changed files are refused or give a sound score, and never crash")
{
    const std::string text = writeScore(sample());
    std::mt19937 random(3);
    int refused = 0;
    for (int i = 0; i < 4000; ++i) {
        std::string changed = text;
        for (int k = 0; k <= i % 3; ++k)
            changed[random() % changed.size()] = "0123456789.,:[]{}\"-abCF#"[random() % 24];
        std::optional<Score> read;
        try {
            read = readScore(changed);
        } catch (const FileError&) {
            ++refused;
        }
        if (read)
            REQUIRE(problemsIn(*read) == "");
    }
    CHECK(refused > 1000);
}

TEST_CASE("Each kind of damage has its own message")
{
    const std::string text = writeScore(sample());
    CHECK(errorFor(replaced(text, "\"version\": 3", "\"version\": 4")).find("newer version") != std::string::npos);
    CHECK(errorFor("{}").find("not a Toccata file") != std::string::npos);
    CHECK(errorFor("[1,2]").find("not a Toccata file") != std::string::npos);
    CHECK(errorFor(replaced(text, "\"length\":\"4\"", "\"length\":\"2\"")).find("too long") != std::string::npos);
    CHECK(errorFor(replaced(text, "\"length\":\"4\"", "\"length\":\"8\"")).find("not full") != std::string::npos);
    CHECK(errorFor(replaced(text, "\"beats\":4", "\"beats\":4294967300")) != "");
    CHECK(errorFor(replaced(text, "\"beats\":4", "\"beats\":0")) != "");
    CHECK(errorFor(replaced(text, "C#5", "H5")).find("pitch") != std::string::npos);
}
