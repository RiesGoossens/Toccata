#pragma once
#include <bit>
#include "input/input.h"
#include "model/instruments.h"

#include <fstream>
#include <sstream>

namespace toccata {

inline std::string readFile(const std::string& path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream out;
    out << in.rdbuf();
    return out.str();
}

class FakeTransport : public Transport {
public:
    std::string play(const Score&, Moment at) override
    {
        from = at;
        playing = true;
        return {};
    }
    void stop() override { playing = false; }
    bool isPlaying() const override { return playing; }

    Moment from;
    bool playing = false;
};

// An empty violin and viola score, driven by key names through the real key map.
struct Session {
    FakeTransport transport;
    Editor editor{makeScore({violin(), viola()}, 8), &transport};
    CommandRegistry commands;
    InputEngine input{editor, commands, KeyMap::fromJson(readFile(TOCCATA_RESOURCES "/keymaps/default.json"))};

    void keys(const std::string& names)
    {
        std::stringstream in(names);
        for (std::string key; in >> key;)
            input.press(key);
    }
    std::string violinPart() const { return describeStaff(editor.score(), 0); }
    std::string violaPart() const { return describeStaff(editor.score(), 1); }
};

// The same with other instruments.
struct Other : Session {
    Other(std::initializer_list<const char*> ids, int bars = 8, const BarInfo& info = {})
    {
        std::vector<Instrument> instruments;
        for (const char* id : ids)
            instruments.push_back(*instrumentById(id));
        editor.open(makeScore(instruments, bars, info));
    }
    std::string part(int staff) const { return describeStaff(editor.score(), staff); }
};

// Every bar must be a whole-bar rest or exactly full, and every ID unique. Triplets must stand together
// and end on a 64th, slurs must have two ends, and marks must be in their bar and in order.
inline std::string problemsIn(const Score& score)
{
    std::map<Id, int> ids;
    std::string out;
    for (const StaffPtr& staff : score.staves) {
        ++ids[staff->id];
        if (int(staff->bars.size()) != score.barCount())
            out += "wrong number of bars; ";
        for (int bar = 0; bar < int(staff->bars.size()); ++bar) {
            const std::string where = staff->instrument.name + " bar " + std::to_string(bar + 1);
            const auto& voices = staff->bars[bar]->voices;
            if (voices.empty() || voices.size() > size_t(maxVoices) || (voices.size() > 1 && voices.back().events.empty()))
                out += where + " has wrong voices; ";
            for (const Voice& voice : voices) {
                std::map<Id, Fraction> triplets;
                Id lastTriplet = 0;
                for (const Event& event : voice.events) {
                    if (event.triplet && event.triplet != lastTriplet && triplets.count(event.triplet))
                        out += where + " has a triplet in pieces; ";
                    lastTriplet = event.triplet;
                    if ((event.tupletNotes != 3 && event.tupletNotes != 5) || (!event.triplet && event.tupletNotes != 3))
                        out += where + " has a wrong tuplet; ";
                    for (const unsigned group : {ornaments, tremolos, arpeggios, breaths}) {
                        if (std::popcount(event.articulations & group) > 1)
                            out += where + " has two signs for one; ";
                    }
                    if (event.triplet)
                        triplets[event.triplet] += event.length();
                    if (event.isRest() && (event.articulations || event.slurStart || event.slurEnd || event.verseCount() || !event.fingering.empty() || event.ornamentAbove || event.ornamentBelow || !event.graces.empty()))
                        out += where + " has a marked rest; ";
                }
                for (const auto& [id, length] : triplets) {
                    ++ids[id];
                    if (!length.isMultipleOf({1, 64}))
                        out += where + " has a triplet that does not add up; ";
                }
                Fraction total;
                for (const Event& event : voice.events) {
                    total += event.length();
                    ++ids[event.id];
                    for (const Note& note : event.notes)
                        ++ids[note.id];
                    for (const Grace& grace : event.graces) {
                        out += grace.notes.empty() ? where + " has an empty grace note; " : "";
                        for (const Note& note : grace.notes)
                            ++ids[note.id];
                    }
                }
                if (!voice.events.empty() && total != score.barInfo[bar].length())
                    out += staff->instrument.name + " bar " + std::to_string(bar + 1) + " has the wrong length; ";
            }
        }
    }
    for (const StaffPtr& staff : score.staves) {
        for (size_t v = 0; v < size_t(maxVoices); ++v) {
            bool open = false;
            for (const BarPtr& bar : staff->bars) {
                if (v >= bar->voices.size())
                    continue;
                for (const Event& event : bar->voices[v].events) {
                    if (event.slurEnd != open && (event.slurEnd || event.slurStart))
                        out += staff->instrument.name + " has a slur with one end; ";
                    open = (open && !event.slurEnd) || event.slurStart;
                }
            }
            if (open)
                out += staff->instrument.name + " has a slur without an end; ";
        }
        for (size_t bar = 0; bar < staff->bars.size(); ++bar) {
            Fraction last;
            std::optional<Fraction> lastClef;
            for (const ClefChange& change : staff->bars[bar]->clefs) {
                if ((lastClef && change.at <= *lastClef) || change.at >= score.barInfo[bar].length())
                    out += staff->instrument.name + " has a clef in the wrong place; ";
                lastClef = change.at;
            }
            for (const Mark& mark : staff->bars[bar]->marks) {
                if (mark.at < last || mark.at >= score.barInfo[bar].length() || (mark.hasLength() != (mark.length > Fraction(0))))
                    out += staff->instrument.name + " has a mark in the wrong place; ";
                last = mark.at;
            }
        }
    }
    for (const BarInfo& info : score.barInfo) {
        if (!info.isValid() || info.length() <= Fraction(0) || (info.pickup && info.shorter == Fraction(0)))
            out += "a bar without a proper length; ";
    }
    if (score.barInfo.empty() || score.barInfo[0].tempo <= 0)
        out += "no tempo; ";
    for (const auto& [id, count] : ids) {
        if (id == 0 || count > 1)
            out += "ID " + std::to_string(id) + " used " + std::to_string(count) + " times; ";
    }
    return out;
}

} // namespace toccata
