#include "files/musicxml.h"

#include "files/musicxmlnames.h"
#include "model/edit.h"
#include "model/instruments.h"
#include "model/notation.h"
#include "model/repeats.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <pugixml.hpp>
#include <set>
#include <tuple>
#include <utility>

namespace toccata {
namespace {

using pugi::xml_node;
using namespace musicxml;

constexpr Fraction grid{1, 64}; // the shortest note

bool named(xml_node node, const char* name) { return std::string_view(node.name()) == name; }
std::string textOf(xml_node node) { return node.text().get(); }

std::string lower(std::string s)
{
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return s;
}

// Without spaces and line breaks at the ends.
std::string trimmed(const std::string& s)
{
    const size_t first = s.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? "" : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
}

std::string replaced(std::string s, const std::string& from, const std::string& to)
{
    for (size_t at = 0; (at = s.find(from, at)) != std::string::npos; at += to.size())
        s.replace(at, from.size(), to);
    return s;
}

Fraction nearest(Fraction time) { return Fraction(std::llround(time.toDouble() * 64), 64); }

// Note values that add up to a length, longest first.
std::vector<Duration> durationsFor(Fraction length)
{
    std::vector<Duration> out;
    while (length >= grid) {
        Duration best{NoteValue::SixtyFourth, 0};
        for (int value = 0; value <= int(NoteValue::SixtyFourth); ++value) {
            for (int dots = 0; dots <= 2; ++dots) {
                const Duration d{NoteValue(value), dots};
                if (d.length() <= length && d.length().isMultipleOf(grid) && d.length() > best.length())
                    best = d;
            }
        }
        out.push_back(best);
        length -= best.length();
    }
    return out;
}

// A note, chord or rest as it is in the file.
struct Raw {
    Fraction start;
    Fraction length;
    Event event;             // without a duration
    int tuplet = 0;          // 3 for triplets, 5 for quintuplets
    bool tripletEnds = false;
    bool uneven = false;     // in another kind of tuplet
    unsigned extends = 0;    // bit 0 if its syllable in the first verse is held for the notes that follow
    unsigned extendEnds = 0;
    bool tiedInto = false;
};

struct Clue { // about an instrument
    std::string name;
    int program = -1;
    int clef = -1; // index into Clef, or -1
    int staves = 1;
    int steps = 0;     // written above the sound
    int semitones = 0;
    int octaveOfClef = 0;
};

// The bars of one part, still by the voices of the file.
struct RawPart {
    Clue clue;
    std::vector<int> clefs;  // of each staff
    std::map<int, int> keys; // by bar, at concert pitch
    // By bar, staff and voice.
    std::map<std::tuple<int, int, int>, std::vector<Raw>> music;
    struct Sign {
        int bar;
        int staff;
        Mark mark;
        Moment end; // of a hairpin or a line
    };
    std::vector<Sign> signs;
    struct Change {
        Moment at;
        int staff;
        Clef clef;
    };
    std::vector<Change> clefChanges;
    bool hasNotes = false;
    bool hasDrums = false;
};

class Reader {
public:
    Imported read(xml_node root)
    {
        std::map<std::string, xml_node> heads;
        for (xml_node head : root.child("part-list").children("score-part"))
            heads[head.attribute("id").value()] = head;
        std::vector<RawPart> parts;
        for (xml_node part : root.children("part")) {
            RawPart raw = readPart(part, heads[part.attribute("id").value()], parts.empty() && !m_hasTime);
            m_hasTime = true;
            if (raw.hasDrums && !raw.hasNotes)
                problem("The drum part \u201C" + raw.clue.name + "\u201D was left out. Toccata cannot show drums yet.");
            else
                parts.push_back(std::move(raw));
        }
        if (parts.empty() || m_bars.empty())
            throw FileError("There is no music in this file that Toccata can show.");
        // Best from a part that does not transpose, because B major can look like C flat major elsewhere.
        const auto concert = std::ranges::find_if(parts, [](const RawPart& p) { return p.clue.semitones % 12 == 0 && !p.keys.empty(); });
        int fifths = 0;
        for (size_t i = 0; i < m_bars.size(); ++i) {
            const std::map<int, int>& keys = concert != parts.end() ? concert->keys : parts.front().keys;
            if (const auto key = keys.find(int(i)); key != keys.end())
                fifths = key->second;
            m_bars[i].info.fifths = fifths;
        }
        Imported out;
        out.score = build(parts);
        out.score.title = titleOf(root);
        for (xml_node creator : root.child("identification").children("creator")) {
            if (std::string_view(creator.attribute("type").value()) == "composer")
                out.score.composer = trimmed(textOf(creator));
        }
        reportChanges();
        out.problems = std::move(m_problems);
        return out;
    }

private:
    struct BarFacts {
        BarInfo info;
        Fraction length; // how much music there is
        bool rehearsalDiffers = false;
        bool unnumbered = false;
    };

    void problem(const std::string& text)
    {
        if (std::ranges::find(m_problems, text) == m_problems.end())
            m_problems.push_back(text);
    }
    void leaveOut(const std::string& what) { ++m_left[what]; }

    // "bar 3" or "bars 3, 5 and 8", but not a hundred of them.
    std::string barsText(const std::set<int>& indices) const
    {
        std::set<int> bars;
        for (int index : indices)
            bars.insert(numberOf(index));
        constexpr size_t most = 8;
        std::string out = bars.size() == 1 ? "bar " : "bars ";
        size_t i = 0;
        for (int bar : bars) {
            if (i == most)
                return out + " and " + std::to_string(bars.size() - most) + " more";
            out += (i == 0 ? "" : i + 1 == bars.size() ? " and " : ", ") + std::to_string(bar);
            ++i;
        }
        return out;
    }

    // Bars count from 1, except for a pickup bar.
    int numberOf(int index) const
    {
        int out = 0;
        for (int i = 0; i <= index && i < int(m_bars.size()); ++i)
            out += !m_bars[size_t(i)].info.pickup;
        return out;
    }
    // The same while reading, when it is not known yet which bars are short.
    std::string likelyNumber(int index) const { return std::to_string(m_bars[0].unnumbered ? index : index + 1); }

    void reportChanges()
    {
        if (!m_longer.empty())
            problem("More music than the time signature allows: a new time signature in " + barsText(m_longer) + ".");
        if (!m_cut.empty())
            problem("Too much music for a bar in Toccata: the end was cut off in " + barsText(m_cut) + ".");
        if (!m_moved.empty())
            problem("Very short or overlapping notes were moved a little in " + barsText(m_moved) + ".");
        if (!m_uneven.empty())
            problem("Groups such as septuplets became ordinary notes that come close. Check " + barsText(m_uneven) + ".");
        if (m_left.empty())
            return;
        std::string list;
        size_t i = 0;
        for (const auto& [what, count] : m_left)
            list += (i++ == 0 ? "" : i == m_left.size() ? " and " : ", ") + what;
        problem("Left out, because Toccata cannot show them yet: " + list + ".");
    }

    static std::string titleOf(xml_node root)
    {
        std::string title = trimmed(textOf(root.child("work").child("work-title")));
        if (title.empty())
            title = trimmed(textOf(root.child("movement-title")));
        for (xml_node credit : root.children("credit")) {
            if (title.empty() && textOf(credit.child("credit-type")) == "title")
                title = trimmed(textOf(credit.child("credit-words")));
        }
        return title;
    }

    static int number(xml_node node, int lowest, int highest, int otherwise)
    {
        if (!node)
            return otherwise;
        const double value = node.text().as_double(otherwise);
        return std::isfinite(value) ? int(std::lround(std::clamp(value, double(lowest), double(highest)))) : otherwise;
    }

    BarFacts& bar(int index)
    {
        while (index >= int(m_bars.size())) {
            BarFacts next;
            if (!m_bars.empty())
                next.info = m_bars.back().info.plain();
            m_bars.push_back(next);
        }
        return m_bars[size_t(index)];
    }

    Fraction timeOf(xml_node duration) const
    {
        const double value = duration.text().as_double();
        if (!std::isfinite(value) || value < 0 || value > 1e9)
            throw FileError("The file is damaged: it has a note with an impossible length.");
        return Fraction(std::llround(value), 4 * int64_t(m_divisions));
    }

    RawPart readPart(xml_node node, xml_node head, bool leads)
    {
        RawPart part;
        part.clue.name = trimmed(replaced(textOf(head.child("part-name")), "\n", " "));
        if (part.clue.name.empty())
            part.clue.name = "Instrument";
        if (const xml_node midi = head.child("midi-instrument").child("midi-program"))
            part.clue.program = number(midi, 1, 128, 1) - 1;
        m_divisions = 1;
        m_open.clear();
        m_ending = 0;
        int index = 0;
        for (xml_node measure : node.children("measure")) {
            if (index >= 5000)
                throw FileError("This score has more bars than Toccata can open.");
            readMeasure(measure, index++, part, leads);
        }
        return part;
    }

    void readMeasure(xml_node measure, int index, RawPart& part, bool leads)
    {
        BarFacts& facts = bar(index);
        if (leads && std::string_view(measure.attribute("implicit").value()) == "yes")
            facts.unnumbered = true;
        m_graces.clear();
        bool endingStops = false;
        Fraction now;
        Fraction reached;
        Fraction chordStart;
        for (xml_node node : measure.children()) {
            if (named(node, "attributes")) {
                readAttributes(node, index, now, part, leads);
            } else if (named(node, "backup")) {
                now = std::max(Fraction(0), now - timeOf(node.child("duration")));
            } else if (named(node, "forward")) {
                now += timeOf(node.child("duration"));
            } else if (named(node, "note")) {
                if (node.child("grace")) {
                    readGrace(node, index);
                    continue;
                }
                const Fraction length = timeOf(node.child("duration"));
                if (node.child("cue")) {
                    leaveOut("cue notes");
                    if (!node.child("chord"))
                        now += length;
                    continue;
                }
                const bool inChord = bool(node.child("chord"));
                if (!inChord)
                    chordStart = now;
                readNote(node, index, inChord, chordStart, length, part);
                if (!inChord)
                    now += length;
            } else if (named(node, "direction")) {
                readDirection(node, index, now, part);
            } else if (named(node, "harmony")) {
                readHarmony(node, index, now, part);
            } else if (named(node, "sound")) {
                readTempo(node.attribute("tempo").as_double(), index);
                readJump(node, "", false, false, now, index);
            } else if (named(node, "barline")) {
                endingStops = readBarline(node, index) || endingStops;
            }
            reached = std::max(reached, now);
        }
        for (const auto& [voice, graces] : m_graces) {
            if (!graces.empty())
                leaveOut("grace notes after the last note of a bar");
        }
        BarFacts& after = bar(index);
        after.length = std::max(after.length, reached);
        if (m_ending)
            after.info.endings = m_ending;
        if (endingStops)
            m_ending = 0;
    }

    // Returns whether an ending is over after this bar.
    bool readBarline(xml_node node, int index)
    {
        BarInfo& info = bar(index).info;
        const xml_node repeat = node.child("repeat");
        if (std::string_view(repeat.attribute("direction").value()) == "forward")
            info.repeatStart = true;
        else if (repeat)
            info.repeatEnd = std::clamp(repeat.attribute("times").as_int(2), 2, 20);
        const xml_node ending = node.child("ending");
        if (!ending)
            return false;
        if (std::string_view(ending.attribute("type").value()) != "start")
            return true;
        const auto endings = endingsFromText(ending.attribute("number").value());
        if (endings && *endings)
            m_ending = *endings;
        else
            leaveOut("some endings");
        return false;
    }

    // Whether a sign or a text sends the player somewhere else.
    bool readJump(xml_node sound, const std::string& words, bool segno, bool coda, Fraction now, int index)
    {
        std::string text = replaced(replaced(lower(words), ".", ""), " ", "");
        text = replaced(replaced(text, "dalsegno", "ds"), "delsegno", "ds");
        text = replaced(text, "dacapo", "dc");
        const auto has = [&](const char* attribute) {
            const std::string_view value = sound.attribute(attribute).value();
            return !value.empty() && value != "no";
        };
        BarInfo& info = bar(index).info;
        const bool capo = has("dacapo") || text == "dc" || text.starts_with("dcal");
        if (capo || has("dalsegno") || text == "ds" || text.starts_with("dsal")) {
            const bool fine = text.find("fine") != std::string::npos;
            const bool toCoda = text.find("coda") != std::string::npos;
            info.jump = capo ? (fine ? Jump::DaCapoAlFine : toCoda ? Jump::DaCapoAlCoda : Jump::DaCapo)
                             : (fine ? Jump::DalSegnoAlFine : toCoda ? Jump::DalSegnoAlCoda : Jump::DalSegno);
            return true;
        }
        // The symbol of the coda also stands where the player leaves, mostly at the end of a bar.
        if (has("tocoda") || text == "tocoda" || (coda && !has("coda") && now > Fraction(0)))
            info.signs |= ToCoda;
        else if (has("fine") || text == "fine")
            info.signs |= Fine;
        else if (segno || has("segno"))
            info.signs |= Segno;
        else if (coda || has("coda"))
            info.signs |= Coda;
        else
            return false;
        return true;
    }

    void readGrace(xml_node node, int index)
    {
        const std::optional<Note> note = readPitch(node, index);
        if (!note || node.child("cue"))
            return;
        std::vector<Grace>& list = m_graces[{std::max(1, node.child("staff").text().as_int(1)) - 1, node.child("voice").text().as_int(1)}];
        if (!node.child("chord") || list.empty()) {
            const auto value = std::ranges::find(valueNames, textOf(node.child("type")));
            const bool slash = std::string_view(node.child("grace").attribute("slash").value()) == "yes";
            list.push_back({{}, value == std::end(valueNames) ? NoteValue::Eighth : NoteValue(value - std::begin(valueNames)), slash});
        }
        list.back().notes.push_back(*note);
    }

    void readAttributes(xml_node node, int index, Fraction now, RawPart& part, bool leads)
    {
        if (const xml_node d = node.child("divisions"))
            m_divisions = number(d, 1, 1'000'000, 1);
        if (const xml_node staves = node.child("staves"))
            part.clue.staves = std::max(part.clue.staves, number(staves, 1, 8, 1));
        for (xml_node clef : node.children("clef"))
            readClef(clef, {index, now}, part);
        if (const xml_node change = node.child("transpose"); change && index == 0) {
            const int octaves = number(change.child("octave-change"), -3, 3, 0);
            const int chromatic = number(change.child("chromatic"), -36, 36, 0);
            // Leaving out the steps is allowed; then the usual interval is meant.
            static constexpr int usual[] = {0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6};
            const int size = std::abs(chromatic);
            const int steps = (chromatic < 0 ? -1 : 1) * (usual[size % 12] + size / 12 * 7);
            part.clue.steps = -(number(change.child("diatonic"), -21, 21, steps) + 7 * octaves);
            part.clue.semitones = -(chromatic + 12 * octaves);
            if (std::abs(7 * part.clue.semitones - 12 * part.clue.steps) > 7)
                part.clue.steps = part.clue.semitones = 0;
        } else if (change && index > 0
                   && number(change.child("chromatic"), -36, 36, 0) + 12 * number(change.child("octave-change"), -3, 3, 0) != -part.clue.semitones) {
            problem("\u201C" + part.clue.name + "\u201D changes to another transposing instrument. Check its notes from bar "
                    + likelyNumber(index) + ".");
        }
        if (const xml_node key = node.child("key"); key.child("fifths")) {
            // The key as it is written, less what the instrument adds.
            const int fifths = number(key.child("fifths"), -11, 11, 0) - (7 * part.clue.semitones - 12 * part.clue.steps);
            part.keys[index] = fifths > 7 ? fifths - 12 : fifths < -7 ? fifths + 12 : fifths;
        }
        BarFacts& facts = bar(index);
        if (const xml_node time = node.child("time"); time.child("beats") && leads) {
            int beats = 0;
            const std::string text = textOf(time.child("beats"));
            for (size_t at = 0; at <= text.size(); at = text.find('+', at) == std::string::npos ? text.size() + 1 : text.find('+', at) + 1)
                beats += std::max(0, std::atoi(text.c_str() + at));
            BarInfo info = facts.info;
            info.beats = beats;
            info.beatUnit = number(time.child("beat-type"), 1, 64, 4);
            if (info.isValid() && info.beats <= 32 && info.beatUnit <= 16)
                facts.info = info;
            else
                problem("The time signature of bar " + likelyNumber(index) + " was changed, because Toccata does not know it.");
        }
    }

    void readClef(xml_node node, Moment at, RawPart& part)
    {
        const size_t staff = size_t(std::clamp(node.attribute("number").as_int(1), 1, 8) - 1);
        const std::string sign = textOf(node.child("sign"));
        const int octave = number(node.child("clef-octave-change"), -2, 2, 0);
        const int line = number(node.child("line"), 1, 5, sign == "C" ? 3 : 2);
        const Clef clef = sign == "F" ? Clef::Bass : sign == "C" ? (line == 4 ? Clef::Tenor : line == 5 ? Clef::Bass : Clef::Alto)
            : octave == -1 ? Clef::Treble8Below : Clef::Treble;
        if (part.clefs.size() <= staff)
            part.clefs.resize(staff + 1, -1);
        if (part.clefs[staff] < 0) {
            part.clefs[staff] = int(clef);
            if (staff == 0)
                part.clue.octaveOfClef = sign == "percussion" || sign == "TAB" ? 0 : octave;
        } else {
            part.clefChanges.push_back({at, int(staff), clef});
        }
    }

    void readTempo(double tempo, int index)
    {
        if (std::isfinite(tempo) && tempo > 0 && bar(index).info.tempo == 0)
            bar(index).info.tempo = std::clamp(tempo, 20.0, 400.0);
    }

    void readDirection(xml_node node, int index, Fraction now, RawPart& part)
    {
        const Fraction at = now + offsetOf(node);
        const int staff = std::max(1, node.child("staff").text().as_int(1)) - 1;
        std::string words;
        bool hasTempo = false;
        bool segno = false;
        bool coda = false;
        for (xml_node type : node.children("direction-type")) {
            for (xml_node what : type.children()) {
                if (named(what, "words")) {
                    words += (words.empty() ? "" : " ") + trimmed(replaced(textOf(what), "\n", " "));
                } else if (named(what, "metronome")) {
                    hasTempo = true;
                    readMetronome(what, index);
                } else if (named(what, "rehearsal")) {
                    BarFacts& facts = bar(index);
                    facts.info.rehearsal = true;
                    m_rehearsals[index] = trimmed(textOf(what));
                } else if (named(what, "dynamics")) {
                    for (xml_node dynamic : what.children())
                        readDynamic(named(dynamic, "other-dynamics") ? trimmed(textOf(dynamic)) : dynamic.name(), index, staff, at, part);
                } else if (named(what, "wedge")) {
                    readWedge(what, index, staff, at, part);
                } else if (named(what, "octave-shift")) {
                    const std::string_view shift = what.attribute("type").value();
                    const int size = what.attribute("size").as_int(8);
                    const bool starts = shift == "up" || shift == "down";
                    if (starts && size != 8 && size != 15)
                        leaveOut("some 8va lines");
                    else if (shift != "continue")
                        readLine(what, starts, {Mark::Ottava, at, size == 15 ? (shift == "up" ? "15mb" : "15ma") : shift == "up" ? "8vb" : "8va"}, index, staff, part);
                } else if (named(what, "pedal")) {
                    const std::string_view pedal = what.attribute("type").value();
                    if (pedal == "stop" || pedal == "change")
                        readLine(what, false, {Mark::Pedal, at}, index, staff, part);
                    if (pedal == "start" || pedal == "change" || pedal == "sostenuto")
                        readLine(what, true, {Mark::Pedal, at}, index, staff, part);
                } else if (named(what, "segno")) {
                    segno = true;
                } else if (named(what, "coda")) {
                    coda = true;
                }
            }
        }
        const xml_node sound = node.child("sound");
        const bool changesTempo = hasTempo || sound.attribute("tempo");
        readTempo(sound.attribute("tempo").as_double(), index);
        if (readJump(sound, words, segno, coda, now, index) || words.empty())
            return;
        BarInfo& info = bar(index).info;
        if (changesTempo && info.tempo > 0 && info.tempoText.empty())
            info.tempoText = words;
        else if (const std::string_view system = node.attribute("system").value(); system == "only-top" || system == "also-top")
            info.text = info.text.empty() || info.text == words ? words : info.text + " " + words;
        else if (info.tempoText != words)
            part.signs.push_back({index, staff, {Mark::Text, at, words}, {}});
    }

    Fraction offsetOf(xml_node node) const
    {
        const double value = node.child("offset").text().as_double();
        return std::isfinite(value) && std::abs(value) < 1e9 ? Fraction(std::llround(value), 4 * int64_t(m_divisions)) : Fraction(0);
    }

    void readMetronome(xml_node node, int index)
    {
        const auto unit = std::ranges::find(valueNames, textOf(node.child("beat-unit")));
        const double perMinute = node.child("per-minute").text().as_double();
        if (unit == std::end(valueNames) || perMinute <= 0)
            return;
        Duration beat{NoteValue(unit - std::begin(valueNames)), 0};
        for ([[maybe_unused]] xml_node dot : node.children("beat-unit-dot"))
            beat.dots = std::min(2, beat.dots + 1);
        if (!(beat == Duration{}))
            problem("Tempos are shown in quarter notes per minute.");
        readTempo(perMinute * beat.length().toDouble() * 4, index);
    }

    void readDynamic(std::string text, int index, int staff, Fraction at, RawPart& part)
    {
        static const std::map<std::string, std::string> near = {{"pppp", "ppp"}, {"ppppp", "ppp"}, {"pppppp", "ppp"},
            {"ffff", "fff"}, {"fffff", "fff"}, {"ffffff", "fff"}, {"sf", "sfz"}, {"fz", "sfz"}, {"sffz", "sfz"}, {"rf", "sfz"}, {"rfz", "sfz"}};
        if (const auto found = near.find(text); found != near.end()) {
            problem("Some dynamics became the nearest ones that Toccata has.");
            text = found->second;
        }
        if (text != "sfz" && std::ranges::find(dynamicLevels(), text) == dynamicLevels().end()) {
            leaveOut("some dynamics");
            return;
        }
        part.signs.push_back({index, staff, {Mark::Dynamic, at, text}, {}});
    }

    void readWedge(xml_node node, int index, int staff, Fraction at, RawPart& part)
    {
        const std::string type = node.attribute("type").value();
        const bool starts = type == "crescendo" || type == "diminuendo";
        if (starts || type == "stop")
            readLine(node, starts, {type == "crescendo" ? Mark::Crescendo : Mark::Diminuendo, at}, index, staff, part);
    }

    // The start or the end of something with a length.
    void readLine(xml_node node, bool starts, const Mark& mark, int index, int staff, RawPart& part)
    {
        const std::pair key{std::string(node.name()), node.attribute("number").as_int(1)};
        if (starts) {
            m_open[key] = RawPart::Sign{index, staff, mark, {}};
        } else if (const auto open = m_open.find(key); open != m_open.end()) {
            open->second.end = {index, mark.at};
            part.signs.push_back(open->second);
            m_open.erase(open);
        }
    }

    static std::string noteName(xml_node node, const char* step, const char* alter)
    {
        std::string out = trimmed(textOf(node.child(step)));
        const int by = number(node.child(alter), -2, 2, 0);
        out += std::string(size_t(std::abs(by)), by < 0 ? 'b' : '#');
        return out;
    }

    void readHarmony(xml_node node, int index, Fraction now, RawPart& part)
    {
        const Fraction at = now + offsetOf(node);
        const int staff = std::max(1, node.child("staff").text().as_int(1)) - 1;
        const xml_node kind = node.child("kind");
        std::string chord;
        if (textOf(kind) == "none") {
            chord = "N.C.";
        } else {
            chord = noteName(node.child("root"), "root-step", "root-alter");
            const std::string name = textOf(kind);
            const auto known = std::ranges::find_if(chordKinds, [&](const auto& k) { return name == k.second; });
            // The text shows what the other program showed, but it leaves some things to the kind.
            if (const pugi::xml_attribute text = kind.attribute("text"); text && *text.value())
                chord += replaced(replaced(replaced(text.value(), "\u266D", "b"), "\u266F", "#"), " ", "");
            else if (known != std::end(chordKinds))
                chord += known->first;
            for (xml_node degree : node.children("degree")) {
                const std::string value = trimmed(textOf(degree.child("degree-value")));
                const int alter = number(degree.child("degree-alter"), -2, 2, 0);
                const std::string sign = alter < 0 ? "b" : alter > 0 ? "#" : "";
                const std::string type = textOf(degree.child("degree-type"));
                if (chord.find(sign + value) == std::string::npos)
                    chord += type == "subtract" ? "no" + value : sign.empty() && type == "add" ? "add" + value : sign + value;
            }
            if (const xml_node bass = node.child("bass"))
                chord += "/" + noteName(bass, "bass-step", "bass-alter");
        }
        if (const auto valid = chordFromText(chord))
            part.signs.push_back({index, staff, {Mark::Chord, at, *valid}, {}});
        else
            leaveOut("some chord symbols");
    }

    std::optional<Note> readPitch(xml_node node, int index)
    {
        const xml_node p = node.child("pitch");
        if (!p)
            return std::nullopt;
        const std::string step = trimmed(textOf(p.child("step")));
        const size_t s = step.size() == 1 ? std::string("CDEFGAB").find(step) : std::string::npos;
        const double alter = p.child("alter").text().as_double();
        if (s == std::string::npos)
            throw FileError("The file is damaged: bar " + likelyNumber(index) + " has a note without a pitch.");
        if (alter != std::round(alter))
            problem("Quarter tones were rounded to the nearest semitone.");
        return Note{0, Pitch{int(s), int(std::clamp(std::round(alter), -2.0, 2.0)), number(p.child("octave"), -1, 9, 4)}};
    }

    void readNote(xml_node node, int index, bool inChord, Fraction start, Fraction length, RawPart& part)
    {
        const int staff = std::max(1, node.child("staff").text().as_int(1)) - 1;
        const int voice = node.child("voice").text().as_int(1);
        std::vector<Raw>& list = part.music[{index, staff, voice}];
        if (node.child("unpitched")) {
            part.hasDrums = true;
            return;
        }
        std::optional<Note> note = readPitch(node, index);
        part.hasNotes = part.hasNotes || note;
        for (xml_node tie : node.children("tie")) {
            if (note && std::string_view(tie.attribute("type").value()) == "start")
                note->tiedToNext = true;
        }
        if (inChord && !list.empty() && list.back().start == start && !list.back().event.isRest()) {
            if (note)
                list.back().event.notes.push_back(*note);
            readNotations(node.children("notations"), list.back());
            return;
        }
        if (length <= Fraction(0))
            return;
        Raw raw;
        raw.start = start;
        raw.length = length;
        if (note) {
            raw.event.notes.push_back(*note);
            raw.event.graces = std::exchange(m_graces[{staff, voice}], {});
        }
        for (xml_node tie : node.children("tie"))
            raw.tiedInto = raw.tiedInto || std::string_view(tie.attribute("type").value()) == "stop";
        if (const xml_node change = node.child("time-modification")) {
            const int actual = number(change.child("actual-notes"), 1, 1000, 1);
            const int normal = number(change.child("normal-notes"), 1, 1000, 1);
            raw.tuplet = 2 * actual == 3 * normal ? 3 : 4 * actual == 5 * normal ? 5 : 0;
            raw.uneven = raw.tuplet == 0 && actual != normal;
        }
        readNotations(node.children("notations"), raw);
        if (note)
            readLyric(node, raw);
        list.push_back(std::move(raw));
    }

    void readNotations(pugi::xml_object_range<pugi::xml_named_node_iterator> all, Raw& raw)
    {
        for (xml_node notations : all) {
            for (xml_node what : notations.children()) {
                const std::string_view type = what.attribute("type").value();
                if (named(what, "slur")) {
                    raw.event.slurStart = raw.event.slurStart || type == "start";
                    raw.event.slurEnd = raw.event.slurEnd || type == "stop";
                } else if (named(what, "tuplet")) {
                    raw.tripletEnds = raw.tripletEnds || type == "stop";
                } else if (named(what, "fermata")) {
                    raw.event.articulations |= Fermata;
                } else if (named(what, "articulations")) {
                    for (xml_node a : what.children())
                        readArticulation(a.name(), raw.event);
                } else if (named(what, "ornaments")) {
                    for (xml_node o : what.children())
                        readOrnament(o, raw.event);
                } else if (named(what, "technical")) {
                    for (xml_node t : what.children())
                        readTechnical(t, raw.event);
                } else if (named(what, "arpeggiate")) {
                    const std::string_view direction = what.attribute("direction").value();
                    addSign(raw.event, direction == "up" ? ArpeggioUp : direction == "down" ? ArpeggioDown : Arpeggio);
                } else if (named(what, "non-arpeggiate")) {
                    leaveOut("brackets beside chords");
                } else if (named(what, "glissando") || named(what, "slide")) {
                    if (type == "start")
                        addSign(raw.event, Glissando);
                }
            }
        }
    }

    // Only one of a kind.
    static void addSign(Event& event, unsigned sign)
    {
        if (!(event.articulations & groupOf(sign)))
            event.articulations |= sign;
    }

    void readTechnical(xml_node node, Event& event)
    {
        const auto known = std::ranges::find_if(technicalNames, [&](const auto& t) { return named(node, t.second); });
        if (known != std::end(technicalNames)) {
            addSign(event, known->first);
            return;
        }
        const std::string text = trimmed(textOf(node));
        const bool finger = named(node, "fingering") && text.size() == 1 && std::string("012345T").find(text) != std::string::npos;
        const bool pluck = named(node, "pluck") && text.size() == 1 && std::string("pima").find(text) != std::string::npos;
        if (finger || pluck)
            event.fingering += (event.fingering.empty() ? "" : "+") + text;
        else
            leaveOut(named(node, "fingering") || named(node, "pluck") ? "some fingerings" : "some playing techniques");
    }

    void readOrnament(xml_node node, Event& event)
    {
        std::string_view name = node.name();
        if (name.starts_with("delayed-"))
            name.remove_prefix(8);
        const auto known = std::ranges::find_if(ornamentNames, [&](const auto& o) { return name == o.second; });
        if (known != std::end(ornamentNames) && !(event.articulations & ornaments))
            event.articulations |= known->first;
        else if (name == "tremolo" && *node.attribute("type").value() && std::string_view(node.attribute("type").value()) != "single")
            leaveOut("tremolos between two notes");
        else if (name == "tremolo")
            addSign(event, number(node, 0, 8, 3) <= 1 ? Tremolo1 : number(node, 0, 8, 3) == 2 ? Tremolo2 : Tremolo3);
        else if (name == "wavy-line")
            leaveOut("lines after trills");
        else if (const std::string text = trimmed(textOf(node)); name == "accidental-mark" && (text == "sharp" || text == "flat" || text == "natural"))
            (std::string_view(node.attribute("placement").value()) == "below" ? event.ornamentBelow : event.ornamentAbove) = text == "sharp" ? 1 : text == "flat" ? -1 : 0;
        else
            leaveOut("some ornaments");
    }

    void readArticulation(std::string_view name, Event& event)
    {
        if (name == "staccato" || name == "staccatissimo" || name == "spiccato")
            event.articulations |= Staccato;
        else if (name == "tenuto")
            event.articulations |= Tenuto;
        else if (name == "accent")
            event.articulations |= Accent;
        else if (name == "strong-accent")
            event.articulations |= Marcato;
        else if (name == "detached-legato")
            event.articulations |= Staccato | Tenuto;
        else if (name == "breath-mark" || name == "caesura")
            addSign(event, name == "caesura" ? Caesura : BreathMark);
        else
            leaveOut("some articulations");
    }

    void readLyric(xml_node node, Raw& raw)
    {
        unsigned seen = 0;
        for (xml_node lyric : node.children("lyric")) {
            const int verse = std::max(1, lyric.attribute("number").as_int(1)) - 1;
            if (verse >= mostVerses || seen & 1u << verse)
                leaveOut("some lyrics");
            else
                readSyllable(lyric, verse, raw);
            seen |= 1u << std::min(verse, mostVerses);
        }
    }

    static void readSyllable(xml_node node, int verse, Raw& raw)
    {
        std::string text;
        for (xml_node part : node.children()) {
            if (named(part, "text"))
                text += textOf(part);
            else if (named(part, "elision"))
                text += "\u203F";
        }
        // A space would start another syllable.
        text = replaced(trimmed(text), " ", "\u00A0");
        const xml_node extend = node.child("extend");
        const std::string_view type = extend.attribute("type").value();
        if (text.empty()) {
            if (extend)
                raw.event.setLyric(verse, "_");
            raw.extendEnds |= extend && type == "stop" ? 1u << verse : 0u;
            return;
        }
        while (text.size() > 1 && text.back() == '-')
            text.pop_back();
        const std::string syllabic = textOf(node.child("syllabic"));
        raw.event.setLyric(verse, (text == "_" ? "" : text) + (syllabic == "begin" || syllabic == "middle" ? "-" : ""));
        raw.extends |= extend && type != "stop" ? 1u << verse : 0u;
    }

    // Building the score

    Score build(std::vector<RawPart>& parts)
    {
        settleBars();
        std::vector<Instrument> instruments;
        std::vector<std::vector<int>> stavesOfFile; // for each instrument, the staves of its part
        std::vector<size_t> partOfFile;
        for (size_t p = 0; p < parts.size(); ++p) {
            const int count = std::max(parts[p].clue.staves, int(parts[p].clefs.size()));
            parts[p].clefs.resize(size_t(count), -1);
            for (int staff = 0; staff < count; staff += 2) {
                // A piano has two staves. Further ones, as for an organ, become instruments of their own.
                Instrument instrument = instrumentFor(parts[p].clue);
                instrument.twoStaves = staff + 1 < count;
                instruments.push_back(instrument);
                stavesOfFile.push_back(instrument.twoStaves ? std::vector{staff, staff + 1} : std::vector{staff});
                partOfFile.push_back(p);
            }
        }
        Score score = makeScore(instruments, int(m_bars.size()));
        for (size_t i = 0; i < m_bars.size(); ++i)
            score.barInfo[i] = m_bars[i].info;
        if (score.barInfo[0].tempo <= 0)
            score.barInfo[0].tempo = 120;
        for (const auto& [index, text] : m_rehearsals) {
            if (score.rehearsalMark(index) != text)
                problem("Rehearsal marks became letters in order: A, B, C.");
        }

        size_t out = 0;
        for (size_t i = 0; i < instruments.size(); ++i) {
            const RawPart& part = parts[partOfFile[i]];
            for (int fileStaff : stavesOfFile[i]) {
                auto staff = std::make_shared<Staff>(*score.staves[out]);
                if (const int clef = part.clefs[size_t(fileStaff)]; clef >= 0)
                    staff->instrument.clef = Clef(clef);
                if (part.clue.octaveOfClef != -1 && staff->instrument.clef == Clef::Treble8Below)
                    staff->instrument.clef = Clef::Treble;
                buildStaff(score, int(out), part, fileStaff, *staff);
                score.staves[out++] = std::move(staff);
            }
        }
        return withoutBrokenTies(score);
    }

    // Gives every bar a time signature that its music fits in.
    void settleBars()
    {
        for (size_t i = 0; i < m_bars.size(); ++i) {
            BarFacts& facts = m_bars[i];
            const Fraction length = nearest(facts.length);
            if (length < facts.info.length()) {
                if (length > Fraction(0)) {
                    facts.info.shorter = length;
                    facts.info.pickup = i == 0 || facts.unnumbered;
                }
                continue;
            }
            if (length == facts.info.length())
                continue;
            BarInfo longer = facts.info;
            longer.beatUnit = std::clamp(int(length.den()), longer.beatUnit, 16);
            const Fraction beats = length * Fraction(longer.beatUnit);
            longer.beats = int(beats.num() / beats.den());
            if (longer.isValid() && longer.beats <= 32 && longer.length() == length) {
                facts.info = longer;
                m_longer.insert(int(i));
            } else {
                m_cut.insert(int(i));
            }
        }
    }

    Instrument instrumentFor(const Clue& clue)
    {
        const std::string name = lower(clue.name);
        const Instrument* known = nullptr;
        // Longer names first, so that "Double Bass" is not taken for "Bass".
        static const std::pair<const char*, const char*> words[] = {
            {"alto sax", "altosax"}, {"altsax", "altosax"}, {"tenor sax", "tenorsax"}, {"tenorsax", "tenorsax"},
            {"double bass", "doublebass"}, {"contrabass", "doublebass"}, {"kontrabass", "doublebass"}, {"contrabas", "doublebass"},
            {"violoncello", "cello"}, {"cello", "cello"}, {"viola", "viola"}, {"altviool", "viola"}, {"bratsche", "viola"},
            {"violin", "violin"}, {"viool", "violin"}, {"piano", "piano"}, {"klavier", "piano"}, {"clarinet", "clarinet"},
            {"klarinet", "clarinet"}, {"trumpet", "trumpet"}, {"trompet", "trumpet"}, {"trombone", "trombone"}, {"posaune", "trombone"},
            {"tuba", "tuba"}, {"horn", "horn"}, {"hoorn", "horn"}, {"flute", "flute"}, {"fluit", "flute"}, {"oboe", "oboe"}, {"hobo", "oboe"},
            {"bassoon", "bassoon"}, {"fagot", "bassoon"}, {"soprano", "soprano"}, {"tenor", "tenor"}, {"alto", "alto"}};
        for (const auto& [word, id] : words) {
            if (!known && name.find(word) != std::string::npos)
                known = instrumentById(id);
        }
        const auto exact = std::ranges::find_if(allInstruments(), [&](const Instrument& i) { return lower(i.name) == name; });
        if (exact != allInstruments().end())
            known = &*exact;
        // A name can mislead: an English horn is no horn. Then the sound decides.
        if (known && clue.program > 0 && family(clue.program) != family(known->midiProgram))
            known = nullptr;
        const auto sameSound = std::ranges::find(allInstruments(), clue.program, &Instrument::midiProgram);
        if (!known && clue.program != 52 && sameSound != allInstruments().end())
            known = &*sameSound;
        Instrument out;
        const int steps = clue.steps - 7 * clue.octaveOfClef;
        const int semitones = clue.semitones - 12 * clue.octaveOfClef;
        if (known) {
            out = *known;
        } else {
            out.id = "imported";
            out.midiProgram = soundNear(clue.program);
            if (out.midiProgram != clue.program)
                problem("\u201C" + clue.name + "\u201D plays with the sound of another instrument.");
        }
        out.name = clue.name;
        // Another size of the same instrument has another range.
        if (known && semitones != known->writtenSemitones) {
            out.lowestMidi = 0;
            out.highestMidi = 127;
        }
        out.writtenSteps = steps;
        out.writtenSemitones = semitones;
        return out;
    }

    // Keyboards and guitars, strings, voices, brass, reeds, flutes, others.
    static int family(int program)
    {
        static constexpr int ends[] = {40, 52, 56, 64, 72, 80};
        return int(std::ranges::upper_bound(ends, program) - std::begin(ends));
    }

    // The most similar sound that Toccata has.
    static int soundNear(int program)
    {
        static constexpr std::pair<int, int> families[] = {{39, 0}, {41, 40}, {42, 41}, {43, 42}, {44, 43}, {52, 40}, {56, 52},
            {58, 56}, {59, 57}, {60, 58}, {61, 60}, {64, 56}, {66, 65}, {68, 66}, {70, 68}, {71, 70}, {72, 71}, {80, 73}};
        for (const auto& [end, sound] : families) {
            if (program < end)
                return sound;
        }
        return 0;
    }

    void buildStaff(Score& score, int index, const RawPart& part, int fileStaff, Staff& staff)
    {
        std::set<int> voices;
        for (const auto& [place, list] : part.music) {
            const auto& [barIndex, s, voice] = place;
            if (s == fileStaff && std::ranges::any_of(list, [](const Raw& r) { return !r.event.isRest(); }))
                voices.insert(voice);
        }
        // Many programs number the voices of the first staff 1 to 4, of the second 5 to 8. Otherwise
        // they become the first to the fourth in order.
        const int lowest = 4 * fileStaff + 1;
        const bool numbered = !voices.empty() && *voices.begin() >= lowest && *voices.rbegin() < lowest + maxVoices;
        std::vector<Bar> bars(m_bars.size());
        size_t next = 0;
        for (int fileVoice : voices) {
            const size_t v = numbered ? size_t(fileVoice - lowest) : next++;
            if (v >= size_t(maxVoices)) {
                problem("A staff has more than four voices. The later ones were left out.");
                break;
            }
            unsigned holds = 0; // by verse
            for (size_t b = 0; b < m_bars.size(); ++b) {
                const auto found = part.music.find({int(b), fileStaff, fileVoice});
                if (found == part.music.end() || std::ranges::none_of(found->second, [](const Raw& r) { return !r.event.isRest(); })) {
                    holds = 0;
                    continue;
                }
                bars[b].voices.resize(std::max(bars[b].voices.size(), v + 1));
                bars[b].voices[v] = buildVoice(score, index, part.clue.octaveOfClef, int(b), found->second, holds);
            }
        }
        for (const RawPart::Sign& sign : part.signs) {
            if (sign.staff != fileStaff)
                continue;
            // At the nearest 64th, or exactly at a note of a triplet.
            const auto place = [&](int barAt, Fraction at) {
                for (const Voice& voice : bars[size_t(barAt)].voices) {
                    Fraction now;
                    for (const Event& event : voice.events) {
                        if (now == at)
                            return at;
                        now += event.length();
                    }
                }
                return nearest(std::max(Fraction(0), at));
            };
            const Fraction length = m_bars[size_t(sign.bar)].info.length();
            Mark mark = sign.mark;
            mark.at = place(sign.bar, mark.at);
            int barIndex = sign.bar;
            if (mark.at >= length) {
                if (mark.hasLength() && barIndex + 1 < int(m_bars.size())) {
                    ++barIndex;
                    mark.at = 0;
                } else {
                    mark.at = length - Fraction(1, 4) > Fraction(0) ? length - Fraction(1, 4) : Fraction(0);
                }
            }
            if (mark.hasLength()) {
                const Moment end{sign.end.bar, std::min(place(sign.end.bar, sign.end.offset), m_bars[size_t(sign.end.bar)].info.length())};
                if (end <= Moment{barIndex, mark.at})
                    continue;
                mark.length = distance(score, {barIndex, mark.at}, end);
            }
            if (mark.kind == Mark::Chord) {
                const Pitch middleC{0, 0, 4};
                const Pitch sound = score.sounding(index, barIndex, middleC);
                mark.text = transposeChord(mark.text, sound.diatonic() - middleC.diatonic(), sound.midi() - middleC.midi());
            }
            std::vector<Mark>& marks = bars[size_t(barIndex)].marks;
            // One of a kind at a moment.
            const auto text = std::ranges::find_if(marks, [&](const Mark& m) { return m.kind == Mark::Text && mark.kind == Mark::Text && m.at == mark.at; });
            if (text != marks.end())
                text->text += " " + mark.text;
            else if (std::ranges::none_of(marks, [&](const Mark& m) { return m.at == mark.at && (m.kind == mark.kind || (m.isHairpin() && mark.isHairpin())); }))
                marks.push_back(mark);
        }
        Clef clef = staff.instrument.clef;
        for (const RawPart::Change& change : part.clefChanges) {
            // One after the last note of a bar is for the next bar.
            Moment at{change.at.bar, nearest(change.at.offset)};
            if (at.offset >= m_bars[size_t(at.bar)].info.length())
                at = {at.bar + 1, 0};
            if (change.staff != fileStaff || at.bar >= int(bars.size()))
                continue;
            std::vector<ClefChange>& clefs = bars[size_t(at.bar)].clefs;
            if (!clefs.empty() && clefs.back().at >= at.offset)
                continue; // the same one again, from another voice
            if (change.clef != clef)
                clefs.push_back({at.offset, change.clef});
            clef = change.clef;
        }
        for (size_t b = 0; b < bars.size(); ++b) {
            std::ranges::stable_sort(bars[b].marks, {}, [](const Mark& m) { return std::pair(m.at, int(m.kind)); });
            while (bars[b].voices.size() > 1 && bars[b].voices.back().events.empty())
                bars[b].voices.pop_back();
            staff.bars[b] = std::make_shared<const Bar>(std::move(bars[b]));
        }
    }

    Voice buildVoice(Score& score, int staff, int octaveOfClef, int barIndex, std::vector<Raw> list, unsigned& holds)
    {
        std::ranges::stable_sort(list, {}, &Raw::start);
        const Fraction length = m_bars[size_t(barIndex)].info.length();
        Voice voice;
        Fraction now;
        const auto rest = [&](Fraction until) {
            for (const Duration& d : durationsFor(until - now))
                voice.events.push_back({score.nextId++, d, {}});
            now = std::max(now, until);
        };
        const auto finishNotes = [&](std::vector<Note>& notes) {
            for (Note& note : notes) {
                note.id = score.nextId++;
                // As it stands on the page, which leaves out an octave that the clef adds.
                const Pitch page = transposeBy(note.pitch(), -7 * octaveOfClef, -12 * octaveOfClef);
                note.content = score.sounding(staff, barIndex, page);
            }
            std::erase_if(notes, [](const Note& n) { return n.pitch().midi() < 0 || n.pitch().midi() > 127; });
            std::ranges::stable_sort(notes, {}, [](const Note& n) { return std::pair(n.pitch().diatonic(), n.pitch().alter); });
            const auto same = std::ranges::unique(notes, {}, [](const Note& n) { return std::pair(n.pitch().diatonic(), n.pitch().alter); });
            notes.erase(same.begin(), same.end());
        };
        const auto finish = [&](Raw& raw) {
            Event& event = raw.event;
            finishNotes(event.notes);
            for (Grace& grace : event.graces)
                finishNotes(grace.notes);
            std::erase_if(event.graces, [](const Grace& grace) { return grace.notes.empty(); });
            if (event.isRest()) {
                event = Event{};
                holds = 0;
                return;
            }
            if (event.notes.size() < 2)
                event.articulations &= ~arpeggios;
            if (!(event.articulations & ornaments)) {
                event.ornamentAbove.reset();
                event.ornamentBelow.reset();
            }
            // A held syllable goes on until the next one or a rest.
            for (int verse = 0; verse < mostVerses; ++verse) {
                const unsigned bit = 1u << verse;
                if (event.lyricOf(verse).empty() && holds & bit && !raw.tiedInto)
                    event.setLyric(verse, "_");
                const std::string text = event.lyricOf(verse);
                const bool goesOn = !(raw.extendEnds & bit) && (raw.extends & bit || (holds & bit && (text == "_" || text.empty())));
                holds = goesOn ? holds | bit : holds & ~bit;
            }
        };
        for (size_t i = 0; i < list.size();) {
            // A whole triplet, if there is one here and it can be written.
            if (const int tuplet = list[i].tuplet; tuplet && list[i].start >= now) {
                const Fraction asWritten(tuplet, normalCount(tuplet));
                size_t end = i;
                Fraction total;
                size_t best = 0; // where it ends: at its bracket, or else as soon as it is a note value
                Fraction bestTotal;
                bool marked = false;
                while (!marked && end < list.size() && list[end].tuplet == tuplet && list[end].start == list[i].start + total) {
                    const auto written = Duration::fromLength(list[end].length * asWritten);
                    if (!written || !written->length().isMultipleOf(grid))
                        break;
                    total += list[end].length;
                    marked = list[end++].tripletEnds;
                    const bool even = total.num() == 1 && (total.den() & (total.den() - 1)) == 0;
                    if (total.isMultipleOf(grid) && (marked || (even && best == 0))) {
                        best = end;
                        bestTotal = total;
                    }
                }
                const bool whole = best > 0;
                end = best;
                total = bestTotal;
                if (whole && list[i].start.isMultipleOf(grid) && list[i].start + total <= length) {
                    rest(list[i].start);
                    const Id triplet = score.nextId++;
                    for (; i < end; ++i) {
                        finish(list[i]);
                        Event event = std::move(list[i].event);
                        event.id = score.nextId++;
                        event.triplet = triplet;
                        event.tupletNotes = tuplet;
                        event.duration = *Duration::fromLength(list[i].length * asWritten);
                        now += list[i].length;
                        voice.events.push_back(std::move(event));
                    }
                    continue;
                }
            }
            Raw& raw = list[i++];
            const Fraction start = std::max(now, nearest(raw.start));
            const Fraction end = std::min(length, nearest(raw.start + raw.length));
            if (start != raw.start || nearest(raw.start + raw.length) != raw.start + raw.length || raw.uneven || raw.tuplet) {
                if (raw.uneven || raw.tuplet)
                    m_uneven.insert(barIndex);
                else
                    m_moved.insert(barIndex);
            }
            if (end <= start)
                continue;
            rest(start);
            finish(raw);
            // A length without a note value of its own becomes several notes with ties.
            const std::vector<Duration> durations = durationsFor(end - start);
            for (size_t d = 0; d < durations.size(); ++d) {
                Event event = d == 0 ? raw.event : continuation(raw.event);
                if (d + 1 < durations.size())
                    event = beginning(std::move(event));
                event.id = score.nextId++;
                event.duration = durations[d];
                for (Note& note : event.notes)
                    note.id = note.id ? note.id : score.nextId++;
                voice.events.push_back(std::move(event));
            }
            now = end;
        }
        rest(length);
        return voice;
    }

    std::vector<std::string> m_problems;
    std::map<std::string, int> m_left; // what was left out, and how often
    // Bars where something was changed.
    std::set<int> m_longer, m_cut, m_moved, m_uneven;
    std::vector<BarFacts> m_bars;
    std::map<int, std::string> m_rehearsals;
    std::map<std::pair<std::string, int>, RawPart::Sign> m_open; // hairpins and lines without an end so far
    std::map<std::pair<int, int>, std::vector<Grace>> m_graces; // of a staff and voice, before the next note
    unsigned m_ending = 0; // the endings that go on
    int m_divisions = 1;
    bool m_hasTime = false;
};

} // namespace

Imported readMusicXml(std::string_view data)
{
    std::string unpacked;
    if (data.starts_with("PK")) {
        unpacked = unpackMxl(data);
        data = unpacked;
    }
    pugi::xml_document xml;
    if (!xml.load_buffer(data.data(), data.size()))
        throw FileError("This is not a complete MusicXML file.");
    if (xml.child("score-timewise"))
        throw FileError("This is an unusual kind of MusicXML, ordered by bar. Export it again as \u201Cpartwise\u201D.");
    const xml_node root = xml.child("score-partwise");
    if (!root)
        throw FileError("This is not a MusicXML score.");
    return Reader().read(root);
}

} // namespace toccata
