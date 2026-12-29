#pragma once
#include "input/input.h"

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

// Every bar must be a whole-bar rest or exactly full, and every ID unique.
inline std::string problemsIn(const Score& score)
{
    std::map<Id, int> ids;
    std::string out;
    for (const StaffPtr& staff : score.staves) {
        ++ids[staff->id];
        if (int(staff->bars.size()) != score.barCount())
            out += "wrong number of bars; ";
        for (int bar = 0; bar < int(staff->bars.size()); ++bar) {
            for (const Voice& voice : staff->bars[bar]->voices) {
                Fraction total;
                for (const Event& event : voice.events) {
                    total += event.duration.length();
                    ++ids[event.id];
                    for (const Note& note : event.notes)
                        ++ids[note.id];
                }
                if (!voice.events.empty() && total != score.barInfo[bar].length())
                    out += staff->instrument.name + " bar " + std::to_string(bar + 1) + " has the wrong length; ";
            }
        }
    }
    for (const auto& [id, count] : ids) {
        if (id == 0 || count > 1)
            out += "ID " + std::to_string(id) + " used " + std::to_string(count) + " times; ";
    }
    return out;
}

} // namespace toccata
