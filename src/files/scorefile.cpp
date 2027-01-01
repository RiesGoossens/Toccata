#include "files/scorefile.h"

#include "model/edit.h"
#include "model/marks.h"
#include "model/repeats.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <nlohmann/json.hpp>
#include <set>

namespace toccata {
namespace {

using Json = nlohmann::ordered_json;

// Raise this when an older Toccata could misread the file.
constexpr int currentVersion = 5;

const char* const valueNames[] = {"1", "2", "4", "8", "16", "32", "64"};
const std::pair<Clef, const char*> clefNames[] = {
    {Clef::Treble, "treble"}, {Clef::Treble8Below, "treble8below"}, {Clef::Alto, "alto"}, {Clef::Tenor, "tenor"}, {Clef::Bass, "bass"}};

const std::pair<Articulation, const char*> articulationNames[] = {
    {Staccato, "staccato"}, {Tenuto, "tenuto"}, {Accent, "accent"}, {Marcato, "marcato"}, {Fermata, "fermata"},
    {Trill, "trill"}, {Turn, "turn"}, {InvertedTurn, "invertedTurn"}, {Mordent, "mordent"}, {ShortTrill, "shortTrill"},
    {Tremolo1, "tremolo1"}, {Tremolo2, "tremolo2"}, {Tremolo3, "tremolo3"}, {Arpeggio, "arpeggio"}, {ArpeggioUp, "arpeggioUp"}, {ArpeggioDown, "arpeggioDown"},
    {Glissando, "glissando"}, {BreathMark, "breath"}, {Caesura, "caesura"}, {DownBow, "downBow"}, {UpBow, "upBow"}, {Harmonic, "harmonic"},
    {Stopped, "stopped"}, {SnapPizzicato, "snapPizzicato"}};
const std::pair<Sign, const char*> signNames[] = {{Segno, "segno"}, {Coda, "coda"}, {ToCoda, "toCoda"}, {Fine, "fine"}};
const std::pair<Mark::Kind, const char*> markNames[] = {{Mark::Chord, "chord"}, {Mark::Dynamic, "dynamic"},
    {Mark::Crescendo, "crescendo"}, {Mark::Diminuendo, "diminuendo"},
    {Mark::Ottava, "octaveLine"}, {Mark::Pedal, "pedal"}, {Mark::Text, "text"}};

[[noreturn]] void damaged(const std::string& what)
{
    throw FileError("The file is damaged: " + what + ".");
}

void check(bool ok, const std::string& what)
{
    if (!ok)
        damaged(what);
}

std::string dump(const Json& json)
{
    return json.dump(-1, ' ', false, Json::error_handler_t::replace);
}

const char* nameOf(Clef clef)
{
    return std::ranges::find(clefNames, clef, &std::pair<Clef, const char*>::first)->second;
}

Json toJson(const Note& note)
{
    Json out{{"id", note.id}, {"pitch", note.pitch().name()}};
    if (note.tiedToNext)
        out["tie"] = true;
    return out;
}

Json toJson(const Voice& voice)
{
    Json events = Json::array();
    for (const Event& event : voice.events) {
        Json e{{"id", event.id},
               {"length", valueNames[int(event.duration.value)] + std::string(size_t(event.duration.dots), '.')}};
        for (const Note& note : event.notes)
            e["notes"].push_back(toJson(note));
        for (const Grace& grace : event.graces) {
            Json g{{"length", valueNames[int(grace.value)]}, {"slash", grace.slash}};
            for (const Note& note : grace.notes)
                g["notes"].push_back(toJson(note));
            e["graceNotes"].push_back(std::move(g));
        }
        if (event.triplet)
            e["triplet"] = event.triplet;
        if (event.triplet && event.tupletNotes != 3)
            e["tupletNotes"] = event.tupletNotes;
        for (const auto& [articulation, name] : articulationNames) {
            if (event.articulations & articulation)
                e["articulations"].push_back(name);
        }
        if (event.slurStart)
            e["slurStart"] = true;
        if (event.slurEnd)
            e["slurEnd"] = true;
        if (!event.lyric.empty())
            e["lyric"] = event.lyric;
        if (!event.verses.empty())
            e["laterVerses"] = event.verses;
        if (!event.fingering.empty())
            e["fingering"] = event.fingering;
        if (!event.fingering.empty() && event.fingeringLift)
            e["fingeringLift"] = event.fingeringLift;
        if (event.ornamentAbove)
            e["ornamentAbove"] = *event.ornamentAbove;
        if (event.ornamentBelow)
            e["ornamentBelow"] = *event.ornamentBelow;
        if (event.lyricLift && event.verseCount() > 0)
            e["lyricLift"] = event.lyricLift;
        for (const auto& [articulation, name] : articulationNames) {
            if (event.articulations & articulation && event.liftOf(articulation))
                e["lifts"][name] = event.liftOf(articulation);
        }
        events.push_back(std::move(e));
    }
    return events;
}

std::string toText(Fraction f)
{
    return std::to_string(f.num()) + "/" + std::to_string(f.den());
}

Json toJson(const Bar& bar)
{
    Json voices = Json::array();
    for (const Voice& voice : bar.voices)
        voices.push_back(toJson(voice));
    if (bar.marks.empty() && bar.clefs.empty())
        return voices;
    Json marks = Json::array();
    for (const Mark& mark : bar.marks) {
        const auto kind = std::ranges::find(markNames, mark.kind, &std::pair<Mark::Kind, const char*>::first);
        Json m{{"kind", kind->second}, {"at", toText(mark.at)}};
        if (mark.hasLength())
            m["length"] = toText(mark.length);
        if (!mark.text.empty())
            m["text"] = mark.text;
        if (mark.lift)
            m["lift"] = mark.lift;
        marks.push_back(std::move(m));
    }
    Json out{{"voices", std::move(voices)}, {"marks", std::move(marks)}};
    for (const ClefChange& change : bar.clefs)
        out["clefs"].push_back({{"clef", nameOf(change.clef)}, {"at", toText(change.at)}});
    return out;
}

Json toJson(const BarInfo& info)
{
    Json out{{"beats", info.beats}, {"beatUnit", info.beatUnit}, {"key", info.fifths}};
    if (info.tempo > 0)
        out["tempo"] = info.tempo;
    if (!info.tempoText.empty())
        out["tempoText"] = info.tempoText;
    if (info.rehearsal)
        out["rehearsalMark"] = true;
    if (info.tempoLift)
        out["tempoLift"] = info.tempoLift;
    if (info.rehearsalLift)
        out["rehearsalLift"] = info.rehearsalLift;
    if (!info.text.empty())
        out["text"] = info.text;
    if (!info.text.empty() && info.textLift)
        out["textLift"] = info.textLift;
    if (info.shorter > Fraction(0))
        out["length"] = toText(info.shorter);
    if (info.pickup)
        out["pickup"] = true;
    if (info.repeatStart)
        out["repeatStart"] = true;
    if (info.repeatEnd)
        out["repeatEnd"] = info.repeatEnd;
    if (info.endings)
        out["endings"] = endingsText(info.endings);
    for (const auto& [sign, name] : signNames) {
        if (info.signs & sign)
            out["signs"].push_back(name);
    }
    if (info.jump != Jump::None)
        out["jump"] = jumpText(info.jump);
    return out;
}

Json toJson(const Instrument& i)
{
    return {{"id", i.id},
            {"name", i.name},
            {"clef", nameOf(i.clef)},
            {"midiProgram", i.midiProgram},
            {"lowest", i.lowestMidi},
            {"highest", i.highestMidi},
            {"writtenSteps", i.writtenSteps},
            {"writtenSemitones", i.writtenSemitones},
            {"twoStaves", i.twoStaves}};
}

int integer(const Json& json, const char* name, int lowest, int highest)
{
    const Json& value = json.at(name);
    check(value.is_number_integer(), std::string(name) + " is not a whole number");
    // Read as unsigned first: a huge value would wrap around to a valid one.
    check(!value.is_number_unsigned() || value.get<uint64_t>() <= uint64_t(INT32_MAX), std::string(name) + " is out of range");
    const int64_t n = value.get<int64_t>();
    check(n >= lowest && n <= highest, std::string(name) + " is out of range");
    return int(n);
}

// Times are multiples of a 64th, or of a third or a fifth of that because of triplets and quintuplets.
Fraction time(const Json& json, const char* name)
{
    const std::string text = json.at(name).get<std::string>();
    const size_t slash = text.find('/');
    int64_t num = 0;
    int64_t den = 0;
    const char* end = text.data() + text.size();
    const auto first = std::from_chars(text.data(), end, num);
    check(slash != std::string::npos && first.ec == std::errc() && first.ptr == text.data() + slash, "a time is not valid");
    const auto second = std::from_chars(first.ptr + 1, end, den);
    check(second.ec == std::errc() && second.ptr == end && num >= 0 && num <= INT32_MAX && den >= 1 && den <= 960
              && Fraction(num, den).isMultipleOf({1, 960}),
          "a time is not valid");
    return {num, den};
}

class Reader {
public:
    explicit Reader(int version) : m_version(version) {}

    Score read(const Json& file)
    {
        Score score;
        score.title = file.at("title").get<std::string>();
        score.composer = file.at("composer").get<std::string>();
        if (m_version > 1)
            score.concertPitch = file.at("concertPitch").get<bool>();
        check(file.at("nextId").is_number_unsigned(), "the next ID is not valid");
        score.nextId = file.at("nextId").get<Id>();
        check(score.nextId < Id(1) << 62, "the next ID is out of range");
        m_nextId = score.nextId;

        for (const Json& bar : file.at("bars")) {
            BarInfo info;
            info.beats = integer(bar, "beats", 1, 32);
            info.beatUnit = integer(bar, "beatUnit", 1, 16);
            info.fifths = integer(bar, "key", -7, 7);
            check(info.isValid(), "a time signature is not valid");
            const bool isFirst = score.barInfo.empty();
            if (m_version > 1) {
                info.tempo = isFirst ? bar.at("tempo").get<double>() : bar.value("tempo", 0.0);
                info.tempoText = bar.value("tempoText", "");
                info.rehearsal = bar.value("rehearsalMark", false);
                info.tempoLift = readLift(bar, "tempoLift");
                info.rehearsalLift = readLift(bar, "rehearsalLift");
                info.text = bar.value("text", "");
                info.textLift = info.text.empty() ? 0 : readLift(bar, "textLift");
            } else if (isFirst) {
                info.tempo = file.at("tempo").get<double>();
            }
            if (m_version > 2)
                readSigns(bar, info);
            check((info.tempo == 0 && !isFirst) || (info.tempo >= 10 && info.tempo <= 600), "a tempo is out of range");
            score.barInfo.push_back(info);
        }
        check(!score.barInfo.empty(), "it has no bars");
        std::set<Id> parts;
        for (const Json& staff : file.at("staves")) {
            score.staves.push_back(std::make_shared<const Staff>(readStaff(staff, score.barInfo)));
            const Id part = score.staves.back()->part;
            const size_t count = score.staves.size();
            // The staves of one part stand together, and so share one ID.
            if (count < 2 || score.staves[count - 2]->part != part) {
                check(parts.insert(part).second, "the staves of one instrument are apart");
                useId(part);
            }
        }
        check(!score.staves.empty(), "it has no staves");
        return withoutBrokenTies(score);
    }

private:
    Id useId(Id id)
    {
        check(id != 0 && id < m_nextId && m_ids.insert(id).second, "an ID is used twice or not valid");
        return id;
    }

    static int readLift(const Json& json, const char* name)
    {
        return json.contains(name) ? integer(json, name, -mostLift, mostLift) : 0;
    }

    static void readSigns(const Json& json, BarInfo& info)
    {
        if (json.contains("length")) {
            info.shorter = time(json, "length");
            check(info.shorter > Fraction(0) && info.isValid() && info.shorter.isMultipleOf({1, 64}), "the length of a bar is not valid");
        }
        info.pickup = json.value("pickup", false);
        check(!info.pickup || info.shorter > Fraction(0), "a pickup bar is not valid");
        info.repeatStart = json.value("repeatStart", false);
        if (json.contains("repeatEnd"))
            info.repeatEnd = integer(json, "repeatEnd", 2, 99);
        const auto endings = endingsFromText(json.value("endings", ""));
        check(endings.has_value(), "an ending is not valid");
        info.endings = *endings;
        if (json.contains("signs")) {
            for (const Json& s : json.at("signs")) {
                const std::string name = s.get<std::string>();
                const auto known = std::ranges::find_if(signNames, [&](const auto& n) { return n.second == name; });
                check(known != std::end(signNames), "a sign is not known");
                info.signs |= known->first;
            }
        }
        if (json.contains("jump")) {
            const std::string text = json.at("jump").get<std::string>();
            for (int j = int(Jump::DaCapo); j <= int(Jump::DalSegnoAlCoda); ++j) {
                if (jumpText(Jump(j)) == text)
                    info.jump = Jump(j);
            }
            check(info.jump != Jump::None, "a sign is not known");
        }
    }

    static Clef readClef(const Json& json)
    {
        const std::string name = json.get<std::string>();
        const auto known = std::ranges::find_if(clefNames, [&](const auto& c) { return c.second == name; });
        check(known != std::end(clefNames), "a clef is not known");
        return known->first;
    }

    static std::vector<ClefChange> readClefs(const Json& json, Fraction barLength)
    {
        std::vector<ClefChange> out;
        for (const Json& c : json) {
            out.push_back({time(c, "at"), readClef(c.at("clef"))});
            check(out.back().at < barLength && (out.size() < 2 || out[out.size() - 2].at < out.back().at), "a clef is in the wrong place");
        }
        return out;
    }

    // By height, as the rest of the app expects.
    std::vector<Note> readNotes(const Json& json, const std::string& where)
    {
        std::vector<Note> out;
        for (const Json& n : json) {
            const auto pitch = Pitch::fromName(n.at("pitch").get<std::string>());
            check(pitch && std::abs(pitch->alter) <= 2 && pitch->midi() >= 0 && pitch->midi() <= 127, where + " has an unknown pitch");
            out.push_back({useId(n.at("id").get<Id>()), *pitch, n.value("tie", false)});
        }
        std::ranges::stable_sort(out, {}, [](const Note& n) { return std::pair(n.pitch().diatonic(), n.pitch().alter); });
        return out;
    }

    Staff readStaff(const Json& json, const std::vector<BarInfo>& infos)
    {
        Staff staff;
        staff.id = useId(json.at("id").get<Id>());
        staff.part = json.at("part").get<Id>();
        const Json& i = json.at("instrument");
        Instrument& instrument = staff.instrument;
        instrument.id = i.at("id").get<std::string>();
        instrument.name = i.at("name").get<std::string>();
        instrument.clef = readClef(i.at("clef"));
        instrument.midiProgram = integer(i, "midiProgram", 0, 127);
        instrument.lowestMidi = integer(i, "lowest", 0, 127);
        instrument.highestMidi = integer(i, "highest", instrument.lowestMidi, 127);
        if (m_version > 1) {
            instrument.writtenSteps = integer(i, "writtenSteps", -21, 21);
            instrument.writtenSemitones = integer(i, "writtenSemitones", -36, 36);
            // An interval that changes the key by more would have no key signature.
            check(std::abs(7 * instrument.writtenSemitones - 12 * instrument.writtenSteps) <= 7, "a transposition is not valid");
        } else {
            instrument.writtenSteps = 7 * integer(i, "writtenOctaves", -2, 2);
            instrument.writtenSemitones = instrument.writtenSteps / 7 * 12;
        }
        instrument.twoStaves = i.at("twoStaves").get<bool>();

        const Json& bars = json.at("bars");
        check(bars.size() == infos.size(), "a staff has the wrong number of bars");
        for (size_t b = 0; b < infos.size(); ++b) {
            const std::string where = "bar " + std::to_string(b + 1) + " of " + instrument.name;
            Bar bar;
            bar.voices.clear();
            const bool withMarks = m_version > 1 && bars[b].is_object();
            for (const Json& voice : withMarks ? bars[b].at("voices") : bars[b])
                bar.voices.push_back(readVoice(voice, infos[b].length(), where));
            if (withMarks)
                bar.marks = readMarks(bars[b].at("marks"), infos[b].length());
            if (withMarks && bars[b].contains("clefs"))
                bar.clefs = readClefs(bars[b].at("clefs"), infos[b].length());
            check(!bar.voices.empty() && bar.voices.size() <= 4, where + " is not valid");
            while (bar.voices.size() > 1 && bar.voices.back().events.empty())
                bar.voices.pop_back();
            staff.bars.push_back(std::make_shared<const Bar>(std::move(bar)));
        }
        return staff;
    }

    static std::vector<Mark> readMarks(const Json& json, Fraction barLength)
    {
        std::vector<Mark> out;
        for (const Json& m : json) {
            const std::string name = m.at("kind").get<std::string>();
            const auto kind = std::ranges::find_if(markNames, [&](const auto& k) { return k.second == name; });
            check(kind != std::end(markNames), "a marking is not known");
            Mark mark{kind->first, time(m, "at")};
            check(mark.at < barLength, "a marking is outside its bar");
            if (mark.hasLength())
                mark.length = time(m, "length");
            if (!mark.hasLength() || mark.kind == Mark::Ottava)
                mark.text = m.at("text").get<std::string>();
            check(mark.kind != Mark::Ottava || octavesOf(mark.text) != 0, "an octave line is not known");
            mark.lift = readLift(m, "lift");
            check(mark.hasLength() ? mark.length > Fraction(0) : !mark.text.empty(), "a marking is empty");
            out.push_back(std::move(mark));
        }
        std::ranges::stable_sort(out, {}, [](const Mark& m) { return std::pair(m.at, int(m.kind)); });
        return out;
    }

    Voice readVoice(const Json& json, Fraction barLength, const std::string& where)
    {
        Voice voice;
        Fraction total;
        Id triplet = 0;
        int tupletNotes = 3;
        Fraction tripletLength;
        const auto endTriplet = [&] {
            check(tripletLength.isMultipleOf({1, 64}), where + " has a triplet that is not complete");
            tripletLength = 0;
        };
        for (const Json& e : json) {
            Event event;
            event.id = useId(e.at("id").get<Id>());
            std::string length = e.at("length").get<std::string>();
            while (!length.empty() && length.back() == '.') {
                length.pop_back();
                ++event.duration.dots;
            }
            const auto value = std::ranges::find(valueNames, length);
            check(value != std::end(valueNames) && event.duration.dots <= 2, where + " has an unknown note value");
            event.duration.value = NoteValue(value - std::begin(valueNames));
            // Nothing finer can be written, and the rest of the app relies on that.
            check(event.duration.length().isMultipleOf({1, 64}), where + " has an unknown note value");
            if (e.contains("notes"))
                event.notes = readNotes(e.at("notes"), where);
            if (e.contains("triplet"))
                event.triplet = e.at("triplet").get<Id>();
            if (e.contains("tupletNotes"))
                event.tupletNotes = integer(e, "tupletNotes", 3, 5);
            check(event.tupletNotes != 4 && (event.triplet || event.tupletNotes == 3), where + " has an unknown group of notes");
            if (event.triplet != triplet) {
                endTriplet();
                triplet = event.triplet;
                if (triplet)
                    useId(triplet);
                tupletNotes = event.tupletNotes;
            }
            check(event.tupletNotes == tupletNotes, where + " has an unknown group of notes");
            if (triplet)
                tripletLength += event.length();
            if (!event.isRest()) {
                if (e.contains("articulations")) {
                    for (const Json& a : e.at("articulations")) {
                        const std::string name = a.get<std::string>();
                        const auto known = std::ranges::find_if(articulationNames, [&](const auto& n) { return n.second == name; });
                        check(known != std::end(articulationNames), where + " has an unknown articulation");
                        event.articulations |= known->first;
                    }
                }
                for (const auto& [sign, name] : articulationNames)
                    check(!(event.articulations & sign) || (event.articulations & groupOf(sign)) == sign, where + " has a note with two signs of one kind");
                if (e.contains("graceNotes")) {
                    for (const Json& g : e.at("graceNotes")) {
                        const auto graceValue = std::ranges::find(valueNames, g.at("length").get<std::string>());
                        check(graceValue != std::end(valueNames), where + " has an unknown note value");
                        event.graces.push_back({readNotes(g.at("notes"), where), NoteValue(graceValue - std::begin(valueNames)), g.at("slash").get<bool>()});
                        check(!event.graces.back().notes.empty(), where + " has an empty grace note");
                    }
                }
                event.slurStart = e.value("slurStart", false);
                event.slurEnd = e.value("slurEnd", false);
                event.lyric = e.value("lyric", "");
                if (e.contains("laterVerses")) {
                    int verse = 1;
                    check(e.at("laterVerses").size() < size_t(mostVerses), where + " has too many verses");
                    for (const Json& v : e.at("laterVerses"))
                        event.setLyric(verse++, v.get<std::string>());
                }
                event.lyricLift = event.verseCount() > 0 ? readLift(e, "lyricLift") : 0;
                event.fingering = e.value("fingering", "");
                event.fingeringLift = event.fingering.empty() ? 0 : readLift(e, "fingeringLift");
                if (e.contains("ornamentAbove") && event.articulations & ornaments)
                    event.ornamentAbove = integer(e, "ornamentAbove", -1, 1);
                if (e.contains("ornamentBelow") && event.articulations & ornaments)
                    event.ornamentBelow = integer(e, "ornamentBelow", -1, 1);
                if (e.contains("lifts")) {
                    for (const auto& [articulation, name] : articulationNames) {
                        if (event.articulations & articulation & ~fixedSigns)
                            event.setLift(articulation, readLift(e.at("lifts"), name));
                    }
                }
            }
            total += event.length();
            check(total <= barLength, where + " is too long");
            voice.events.push_back(std::move(event));
        }
        endTriplet();
        check(voice.events.empty() || total == barLength, where + " is not full");
        return voice;
    }

    int m_version;
    std::set<Id> m_ids;
    Id m_nextId = 0;
};

} // namespace

std::string writeScore(const Score& score)
{
    std::string out = "{\n\"format\": \"toccata\",\n\"version\": " + std::to_string(currentVersion);
    out += ",\n\"title\": " + dump(score.title);
    out += ",\n\"composer\": " + dump(score.composer);
    out += std::string(",\n\"concertPitch\": ") + (score.concertPitch ? "true" : "false");
    out += ",\n\"nextId\": " + std::to_string(score.nextId);
    out += ",\n\"bars\": [";
    const char* separator = "\n";
    for (const BarInfo& info : score.barInfo) {
        out += separator + dump(toJson(info));
        separator = ",\n";
    }
    out += "\n],\n\"staves\": [";
    separator = "\n";
    for (const StaffPtr& staff : score.staves) {
        out += separator;
        out += "{\"id\": " + std::to_string(staff->id) + ", \"part\": " + std::to_string(staff->part);
        out += ",\n\"instrument\": " + dump(toJson(staff->instrument));
        out += ",\n\"bars\": [";
        const char* barSeparator = "\n";
        for (const BarPtr& bar : staff->bars) {
            out += barSeparator + dump(toJson(*bar));
            barSeparator = ",\n";
        }
        out += "\n]}";
        separator = ",\n";
    }
    return out + "\n]\n}\n";
}

Score readScore(std::string_view text)
{
    Json file;
    try {
        file = Json::parse(text);
    } catch (const std::exception&) {
        throw FileError("This is not a complete Toccata file.");
    }
    if (!file.is_object() || !file.contains("format") || file["format"] != "toccata" || !file.contains("version")
        || !file["version"].is_number_integer())
        throw FileError("This is not a Toccata file.");
    if (file["version"] > currentVersion)
        throw FileError("This file was made by a newer version of Toccata. Update Toccata to open it.");
    try {
        check(file["version"] >= 1, "its version number is not valid");
        return Reader(file["version"].get<int>()).read(file);
    } catch (const nlohmann::json::exception&) {
        damaged("something is missing or has the wrong form");
    }
}

} // namespace toccata
