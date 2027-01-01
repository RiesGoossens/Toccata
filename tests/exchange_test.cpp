#include "files/musicxml.h"
#include "helpers.h"
#include "random_edits.h"

#include <algorithm>
#include <catch2/catch_test_macros.hpp>
#include <zlib.h>

using namespace toccata;

namespace {

// What the music says, without IDs. A voice with only rests counts as empty.
std::string musicOf(const Score& score)
{
    std::stringstream out;
    out << score.title << "|" << score.composer << "\n";
    for (const BarInfo& i : score.barInfo)
        out << i.beats << "/" << i.beatUnit << " " << i.fifths << " " << i.tempo << i.tempoText << i.text << i.rehearsal << " " << i.length().toDouble() << i.pickup << i.repeatStart
            << i.repeatEnd << " " << i.endings << " " << i.signs << " " << int(i.jump) << "; ";
    for (int s = 0; s < score.staffCount(); ++s) {
        const StaffPtr& staff = score.staves[size_t(s)];
        const Instrument& i = staff->instrument;
        out << "\n" << i.id << " " << i.name << " " << int(score.clefAt(s, {0, 0})) << " " << i.midiProgram << " " << i.writtenSemitones << i.twoStaves << i.lowestMidi;
        for (size_t b = 0; b < staff->bars.size(); ++b) {
            out << "\n " << b + 1 << ":";
            const Bar& bar = *staff->bars[b];
            for (size_t v = 0; v < bar.voices.size(); ++v) {
                const std::vector<Event>& events = bar.voices[v].events;
                if (std::ranges::all_of(events, &Event::isRest))
                    continue;
                out << " v" << v + 1;
                Id triplet = 0;
                for (const Event& e : events) {
                    out << " " << int(e.duration.value) << std::string(size_t(e.duration.dots), '.');
                    if (e.triplet)
                        out << (e.triplet == triplet ? "t" : "T") << e.tupletNotes;
                    triplet = e.triplet;
                    for (const Grace& g : e.graces) {
                        out << "<" << int(g.value) << g.slash;
                        for (const Note& n : g.notes)
                            out << n.pitch().name();
                        out << ">";
                    }
                    for (const Note& n : e.notes)
                        out << n.pitch().name() << (n.tiedToNext ? "~" : "");
                    out << (e.slurStart ? "(" : "") << (e.slurEnd ? ")" : "") << (e.articulations ? std::to_string(e.articulations) : "") << e.lyric;
                    for (int verse = 1; verse < e.verseCount(); ++verse)
                        out << "/" << e.lyricOf(verse);
                    out << e.fingering << "^" << e.ornamentAbove.value_or(9) << e.ornamentBelow.value_or(9);
                }
            }
            for (const ClefChange& c : bar.clefs) {
                if (b > 0 || c.at > Fraction(0))
                    out << " clef" << int(c.clef) << "@" << c.at.toDouble();
            }
            std::vector<std::string> marks;
            for (Mark m : bar.marks) {
                // A hairpin that goes on after the last bar ends there.
                const Moment at{int(b), m.at};
                m.length = std::min(m.length, distance(score, at, {score.barCount(), 0}));
                marks.push_back(" [" + std::to_string(m.at.toDouble()) + " " + std::to_string(m.kind) + m.text + " " + std::to_string(m.length.toDouble()) + "]");
            }
            std::ranges::sort(marks);
            for (const std::string& m : marks)
                out << m;
        }
    }
    return out.str();
}

std::string file(const std::string& measures, const std::string& name = "Violin", const std::string& more = "")
{
    return "<score-partwise><part-list><score-part id='P1'><part-name>" + name + "</part-name>" + more
        + "</score-part></part-list><part id='P1'>" + measures + "</part></score-partwise>";
}
std::string note(const std::string& step, int duration, const std::string& more = "", int octave = 4)
{
    return "<note><pitch><step>" + step + "</step><octave>" + std::to_string(octave) + "</octave></pitch><duration>"
        + std::to_string(duration) + "</duration>" + more + "</note>";
}
const std::string start = "<attributes><divisions>4</divisions><key><fifths>0</fifths></key><time><beats>4</beats><beat-type>4</beat-type></time></attributes>";

std::string problemsOf(const Imported& in)
{
    std::string out;
    for (const std::string& p : in.problems)
        out += p + "\n";
    return out;
}
bool contains(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

std::string errorFor(const std::string& data)
{
    try {
        readMusicXml(data);
        return "";
    } catch (const FileError& e) {
        return e.what();
    }
}

void number(std::string& out, size_t value, int bytes)
{
    for (int i = 0; i < bytes; ++i)
        out += char(value >> (8 * i) & 0xFF);
}
// A zip archive as other programs write it.
std::string zip(const std::vector<std::pair<std::string, std::string>>& files, bool packed)
{
    std::string out;
    std::string list;
    for (const auto& [name, text] : files) {
        std::string data = text;
        if (packed) {
            z_stream s{};
            REQUIRE(deflateInit2(&s, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK);
            data.resize(text.size() + 100);
            s.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(text.data()));
            s.avail_in = uInt(text.size());
            s.next_out = reinterpret_cast<Bytef*>(data.data());
            s.avail_out = uInt(data.size());
            REQUIRE(deflate(&s, Z_FINISH) == Z_STREAM_END);
            data.resize(s.total_out);
            deflateEnd(&s);
        }
        const size_t at = out.size();
        const auto common = [&](std::string& to) {
            number(to, 20, 2), number(to, 0, 2), number(to, packed ? 8 : 0, 2), number(to, 0, 4), number(to, 0, 4);
            number(to, data.size(), 4), number(to, text.size(), 4), number(to, name.size(), 2), number(to, 0, 2);
        };
        number(out, 0x04034B50, 4), common(out);
        out += name + data;
        number(list, 0x02014B50, 4), number(list, 20, 2), common(list);
        number(list, 0, 2), number(list, 0, 2), number(list, 0, 2), number(list, 0, 4), number(list, at, 4);
        list += name;
    }
    const size_t at = out.size();
    out += list;
    number(out, 0x06054B50, 4), number(out, 0, 4), number(out, files.size(), 2), number(out, files.size(), 2);
    number(out, list.size(), 4), number(out, at, 4), number(out, 0, 2);
    return out;
}

} // namespace

TEST_CASE("Random scores survive MusicXML unchanged")
{
    for (unsigned seed = 21; seed <= 24; ++seed) {
        RandomEdits random(seed);
        for (int i = 0; i < 400; ++i) {
            random.step();
            if (i % 8)
                continue;
            INFO("seed " << seed << ", step " << i);
            const Imported back = readMusicXml(writeMusicXml(random.score));
            REQUIRE(problemsOf(back) == "");
            REQUIRE(problemsIn(back.score) == "");
            std::stringstream is(musicOf(back.score));
            std::stringstream was(musicOf(random.score));
            for (std::string a, b; std::getline(was, b);) {
                std::getline(is, a);
                REQUIRE(a == b);
            }
        }
    }
}

TEST_CASE("Every instrument survives MusicXML in every key")
{
    for (int fifths = -7; fifths <= 7; ++fifths) {
        BarInfo info;
        info.fifths = fifths;
        Score score = makeScore(allInstruments(), 2, info);
        score.title = "K\u00F6ln & <Tokyo>";
        score.composer = "\"A\" \u4F5C";
        for (int staff = 0; staff < score.staffCount(); ++staff) {
            score = writeEvent(score, staff, 0, {0, 0}, {1, 4}, {{*Pitch::fromName("C4")}, {*Pitch::fromName("F#4")}});
            score = *withChords(score, staff, {0, 0}, "Bb7/D N.C. F#m7b5 Cweird");
        }
        INFO("key " << fifths);
        const Imported back = readMusicXml(writeMusicXml(score));
        CHECK(problemsOf(back) == "");
        CHECK(musicOf(back.score) == musicOf(score));
        // A transposing part alone may get B major for C flat major, but it sounds the same.
        for (const StaffPtr& s : score.staves) {
            const Imported alone = readMusicXml(writeMusicXml(partOf(score, s->part)));
            REQUIRE(alone.score.bar(0, 0).voices[0].events[0].notes[1].pitch().midi() == 66);
            REQUIRE((alone.score.barInfo[0].fifths - fifths) % 12 == 0);
        }
    }
}

TEST_CASE("The file says what players read")
{
    const Score score = makeScore({*instrumentById("clarinet"), *instrumentById("tenor")}, 1);
    const std::string xml = writeMusicXml(writeEvent(score, 0, 0, {0, 0}, {1, 1}, {{*Pitch::fromName("C4")}}));
    CHECK(contains(xml, "<step>D</step>"));
    CHECK(contains(xml, "<chromatic>-2</chromatic>"));
    CHECK(contains(xml, "<fifths>2</fifths>"));
    CHECK(contains(xml, "<clef-octave-change>-1</clef-octave-change>"));
    CHECK(contains(xml, "<midi-program>72</midi-program>"));
}

TEST_CASE("Files of other programs")
{
    SECTION("a pickup bar stays short")
    {
        const Imported in = readMusicXml(file("<measure implicit='yes'>" + start + note("G", 4) + "</measure><measure>" + note("C", 16, "", 5) + "</measure>"));
        CHECK(describeStaff(in.score, 0) == "G4/4 | C5/1");
        CHECK(in.score.barInfo[0].pickup);
        CHECK(problemsOf(in) == "");
        CHECK(problemsIn(in.score) == "");
    }
    SECTION("a quintuplet stays one, and a septuplet becomes notes that come close")
    {
        std::string five;
        for (const char* step : {"C", "D", "E", "F", "G"})
            five += note(step, 4, "<time-modification><actual-notes>5</actual-notes><normal-notes>4</normal-notes></time-modification>");
        const Imported in = readMusicXml(file("<measure>" + start + "<attributes><divisions>20</divisions></attributes>" + five + note("C", 60) + "</measure>"));
        CHECK(problemsOf(in) == "");
        CHECK(describeStaff(in.score, 0) == "{5:C4/16 D4/16 E4/16 F4/16 G4/16} C4/2.");
        std::string seven;
        for (const char* step : {"C", "D", "E", "F", "G", "A", "B"})
            seven += note(step, 4, "<time-modification><actual-notes>7</actual-notes><normal-notes>4</normal-notes></time-modification>");
        const Imported other = readMusicXml(file("<measure>" + start + "<attributes><divisions>28</divisions></attributes>" + seven + note("C", 84) + "</measure>"));
        CHECK(problemsIn(other.score) == "");
        CHECK(contains(problemsOf(other), "septuplets"));
    }
    SECTION("triplets without brackets, and an eighth and a quarter")
    {
        const std::string t = "<time-modification><actual-notes>3</actual-notes><normal-notes>2</normal-notes></time-modification>";
        const Imported in = readMusicXml(file("<measure>" + start + "<attributes><divisions>6</divisions></attributes>" + note("C", 2, t) + note("D", 2, t)
            + note("E", 2, t) + note("C", 4, t) + note("D", 2, t) + note("E", 12) + "</measure>"));
        const std::vector<Event>& e = in.score.bar(0, 0).voices[0].events;
        REQUIRE(e.size() == 6);
        CHECK((e[0].triplet && e[0].triplet == e[2].triplet && e[3].triplet == e[4].triplet && e[2].triplet != e[3].triplet && !e[5].triplet));
        CHECK(problemsOf(in) == "");
    }
    SECTION("a bar that is too long gets its own time signature")
    {
        const Imported in = readMusicXml(file("<measure>" + start + note("C", 16) + note("D", 4) + "</measure><measure>" + note("C", 16) + "</measure>"));
        CHECK(in.score.barInfo[0].beats == 5);
        CHECK(in.score.barInfo[1].beats == 4);
        CHECK(problemsIn(in.score) == "");
    }
    SECTION("what cannot be shown is named")
    {
        const Imported in = readMusicXml(file("<measure>" + start + "<note><grace/><pitch><step>C</step><octave>5</octave></pitch></note>"
            + note("C", 16, "<notations><ornaments><tremolo type='start'>3</tremolo></ornaments></notations><lyric number='1'><text>one two</text></lyric><lyric number='2'><text>x</text></lyric><lyric number='9'><text>y</text></lyric>")
            + "<note><grace/><pitch><step>D</step><octave>5</octave></pitch></note></measure>"));
        CHECK(problemsOf(in) == "Left out, because Toccata cannot show them yet: grace notes after the last note of a bar, some lyrics and tremolos between two notes.\n");
        CHECK(in.score.bar(0, 0).voices[0].events[0].graces.size() == 1);
        CHECK(in.score.bar(0, 0).voices[0].events[0].lyric == "one\u00A0two");
    }
    SECTION("repeats, endings and signs as other programs write them")
    {
        const auto direction = [](const std::string& type, const std::string& sound = "") { return "<direction><direction-type>" + type + "</direction-type>" + sound + "</direction>"; };
        const std::string c = note("C", 16);
        const Imported in = readMusicXml(file("<measure>" + start + "<barline location='left'><repeat direction='forward'/></barline>" + direction("<segno/>") + c + "</measure><measure>"
            + "<barline location='left'><ending number='1' type='start'/></barline>" + c + "</measure><measure>" + c
            + "<barline location='right'><ending number='1' type='stop'/><repeat direction='backward'/></barline></measure><measure>"
            + "<barline location='left'><ending number='2' type='start'/></barline>" + c + direction("<words>To Coda</words>") + "<barline location='right'><ending number='2' type='discontinue'/></barline></measure><measure>"
            + c + direction("<words>D.S. al Coda</words>", "<sound dalsegno='segno'/>") + "</measure><measure>" + direction("<coda/>") + c + "</measure><measure>"
            + c + direction("<words>dolce</words>") + "</measure>"));
        const std::vector<BarInfo>& info = in.score.barInfo;
        CHECK(info[0].repeatStart);
        CHECK(info[0].signs == unsigned(Segno));
        CHECK((info[1].endings == 1u && info[2].endings == 1u && info[3].endings == 2u && info[4].endings == 0u));
        CHECK(info[2].repeatEnd == 2);
        CHECK(info[3].signs == unsigned(ToCoda));
        CHECK(info[4].jump == Jump::DalSegnoAlCoda);
        CHECK(info[5].signs == unsigned(Coda));
        CHECK(problemsOf(in) == "");
        CHECK(textAt(in.score, 0, {6, {3, 4}}) == "dolce");
    }
    SECTION("clefs change in the middle and at the end of a bar")
    {
        const auto clef = [](const std::string& sign, int line) { return "<attributes><clef><sign>" + sign + "</sign><line>" + std::to_string(line) + "</line></clef></attributes>"; };
        const Imported in = readMusicXml(file("<measure>" + start + clef("F", 4) + note("C", 8) + clef("C", 4) + note("C", 8) + clef("G", 2) + "</measure><measure>"
            + clef("G", 2) + note("C", 16) + "</measure>", "Cello"));
        CHECK(in.score.staves[0]->instrument.clef == Clef::Bass);
        CHECK(in.score.bar(0, 0).clefs == std::vector{ClefChange{{1, 2}, Clef::Tenor}});
        CHECK(in.score.bar(0, 1).clefs == std::vector{ClefChange{0, Clef::Treble}});
        CHECK(problemsOf(in) == "");
    }
    SECTION("a piccolo keeps its sound, whichever way its octave is written")
    {
        const std::string clef = "<attributes><clef><sign>G</sign><line>2</line><clef-octave-change>1</clef-octave-change></clef></attributes>";
        const std::string change = "<attributes><transpose><diatonic>0</diatonic><chromatic>0</chromatic><octave-change>1</octave-change></transpose></attributes>";
        const Imported a = readMusicXml(file("<measure>" + start + clef + note("C", 16, "", 6) + "</measure>", "Piccolo"));
        const Imported b = readMusicXml(file("<measure>" + start + change + note("C", 16, "", 5) + "</measure>", "Piccolo"));
        for (const Score& s : {a.score, b.score}) {
            CHECK(s.bar(0, 0).voices[0].events[0].notes[0].pitch().name() == "C6");
            CHECK(s.written(0, 0, *Pitch::fromName("C6")).name() == "C5");
        }
    }
    SECTION("instruments by name and by sound")
    {
        const auto idOf = [&](const std::string& name, int program) {
            return readMusicXml(file("<measure>" + start + note("C", 16) + "</measure>", name, "<midi-instrument id='x'><midi-program>" + std::to_string(program + 1) + "</midi-program></midi-instrument>"))
                .score.staves[0]->instrument.id;
        };
        CHECK(idOf("Violoncello", 42) == "cello");
        CHECK(idOf("Viola", 48) == "viola");
        CHECK(idOf("English Horn", 69) == "imported");
        CHECK(idOf("Klavier", 0) == "piano");
        CHECK(idOf("Bass", 52) == "bass");
        CHECK(idOf("Bass Guitar", 33) == "imported");
        CHECK(idOf("Trompete", 56) == "trumpet");
    }
    SECTION("drums are left out, and a file with nothing else is refused")
    {
        CHECK(contains(errorFor(file("<measure>" + start + "<note><unpitched/><duration>16</duration></note></measure>", "Drums")), "no music"));
    }
}

TEST_CASE("Compressed MusicXML opens")
{
    const std::string xml = file("<measure>" + start + note("C", 16) + "</measure>");
    const std::string container = "<container><rootfiles><rootfile full-path='music/score.xml'/></rootfiles></container>";
    for (bool packed : {false, true}) {
        const std::string data = zip({{"META-INF/container.xml", container}, {"other.xml", "<x/>"}, {"music/score.xml", xml}}, packed);
        CHECK(readMusicXml(data).score.barCount() == 1);
        for (size_t length = 2; length < data.size(); length += 7)
            CHECK(errorFor(data.substr(0, length)) != "");
    }
    CHECK(errorFor(zip({{"picture.png", "x"}}, false)) == "There is no music in this file.");
}

TEST_CASE("Damaged MusicXML is refused or gives a sound score, and never crashes")
{
    RandomEdits random(9);
    for (int i = 0; i < 60; ++i)
        random.step();
    const std::string good = writeMusicXml(random.score);
    CHECK(errorFor("") != "");
    CHECK(errorFor("hello") != "");
    CHECK(errorFor("<score-timewise/>") != "");
    for (size_t length = 0; length + 20 < good.size(); length += good.size() / 40)
        CHECK(errorFor(good.substr(0, length)) != "");
    std::mt19937 dice(4);
    for (int i = 0; i < 300; ++i) {
        std::string bad = good;
        for (int n = 0; n < 4; ++n)
            bad[dice() % bad.size()] = "0159-<>/ eE."[dice() % 12];
        // Numbers inside elements, so that the file stays readable.
        for (int n = 0; n < 6; ++n) {
            const size_t at = bad.find_first_of("0123456789", dice() % bad.size());
            if (at != std::string::npos)
                bad[at] = "019-"[dice() % 4];
        }
        INFO("round " << i);
        try {
            const Imported in = readMusicXml(bad);
            REQUIRE(problemsIn(in.score) == "");
            REQUIRE_NOTHROW(readScore(writeScore(in.score)));
        } catch (const FileError&) {
        }
    }
}
