#include "files/scorefile.h"

#include "model/edit.h"

#include <algorithm>
#include <charconv>
#include <nlohmann/json.hpp>
#include <set>

namespace toccata {
namespace {

using Json = nlohmann::ordered_json;

// Raise this when an older Toccata could misread the file.
constexpr int currentVersion = 2;

const char* const valueNames[] = {"1", "2", "4", "8", "16", "32", "64"};
const std::pair<Clef, const char*> clefNames[] = {
    {Clef::Treble, "treble"}, {Clef::Treble8Below, "treble8below"}, {Clef::Alto, "alto"}, {Clef::Bass, "bass"}};

const std::pair<Articulation, const char*> articulationNames[] = {
    {Staccato, "staccato"}, {Tenuto, "tenuto"}, {Accent, "accent"}, {Marcato, "marcato"}, {Fermata, "fermata"}};
const std::pair<Mark::Kind, const char*> markNames[] = {{Mark::Chord, "chord"}, {Mark::Dynamic, "dynamic"},
    {Mark::Crescendo, "crescendo"}, {Mark::Diminuendo, "diminuendo"}};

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

Json toJson(const Voice& voice)
{
    Json events = Json::array();
    for (const Event& event : voice.events) {
        Json e{{"id", event.id},
               {"length", valueNames[int(event.duration.value)] + std::string(size_t(event.duration.dots), '.')}};
        for (const Note& note : event.notes) {
            Json n{{"id", note.id}, {"pitch", note.pitch().name()}};
            if (note.tiedToNext)
                n["tie"] = true;
            e["notes"].push_back(std::move(n));
        }
        if (event.triplet)
            e["triplet"] = event.triplet;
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
    if (bar.marks.empty())
        return voices;
    Json marks = Json::array();
    for (const Mark& mark : bar.marks) {
        const auto kind = std::ranges::find(markNames, mark.kind, &std::pair<Mark::Kind, const char*>::first);
        Json m{{"kind", kind->second}, {"at", toText(mark.at)}};
        if (mark.isHairpin())
            m["length"] = toText(mark.length);
        else
            m["text"] = mark.text;
        marks.push_back(std::move(m));
    }
    return {{"voices", std::move(voices)}, {"marks", std::move(marks)}};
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
    return out;
}

Json toJson(const Instrument& i)
{
    const auto clef = std::ranges::find(clefNames, i.clef, &std::pair<Clef, const char*>::first);
    return {{"id", i.id},
            {"name", i.name},
            {"clef", clef->second},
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

// Times are multiples of a 64th, or of a third of that because of triplets.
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
    check(second.ec == std::errc() && second.ptr == end && num >= 0 && num <= INT32_MAX && den >= 1 && den <= 192
              && Fraction(num, den).isMultipleOf({1, 192}),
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
            } else if (isFirst) {
                info.tempo = file.at("tempo").get<double>();
            }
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

    Staff readStaff(const Json& json, const std::vector<BarInfo>& infos)
    {
        Staff staff;
        staff.id = useId(json.at("id").get<Id>());
        staff.part = json.at("part").get<Id>();
        const Json& i = json.at("instrument");
        Instrument& instrument = staff.instrument;
        instrument.id = i.at("id").get<std::string>();
        instrument.name = i.at("name").get<std::string>();
        const std::string clef = i.at("clef").get<std::string>();
        const auto known = std::ranges::find_if(clefNames, [&](const auto& c) { return c.second == clef; });
        check(known != std::end(clefNames), "a clef is not known");
        instrument.clef = known->first;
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
            if (mark.isHairpin())
                mark.length = time(m, "length");
            else
                mark.text = m.at("text").get<std::string>();
            check(mark.isHairpin() ? mark.length > Fraction(0) : !mark.text.empty(), "a marking is empty");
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
            if (e.contains("notes")) {
                for (const Json& n : e.at("notes")) {
                    const auto pitch = Pitch::fromName(n.at("pitch").get<std::string>());
                    check(pitch && std::abs(pitch->alter) <= 2 && pitch->midi() >= 0 && pitch->midi() <= 127,
                          where + " has an unknown pitch");
                    event.notes.push_back({useId(n.at("id").get<Id>()), *pitch, n.value("tie", false)});
                }
                std::ranges::stable_sort(event.notes, {}, [](const Note& n) {
                    return std::pair(n.pitch().diatonic(), n.pitch().alter);
                });
            }
            if (e.contains("triplet"))
                event.triplet = e.at("triplet").get<Id>();
            if (event.triplet != triplet) {
                endTriplet();
                triplet = event.triplet;
                if (triplet)
                    useId(triplet);
            }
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
                event.slurStart = e.value("slurStart", false);
                event.slurEnd = e.value("slurEnd", false);
                event.lyric = e.value("lyric", "");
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
