#include "model/instruments.h"

#include <algorithm>

namespace toccata {

const std::vector<Instrument>& allInstruments()
{
    // id, name, clef, MIDI program, lowest and highest sounding note, written octaves above the sound, two staves
    static const std::vector<Instrument> list = {
        {"flute", "Flute", Clef::Treble, 73, 60, 96},
        {"oboe", "Oboe", Clef::Treble, 68, 58, 91},
        {"bassoon", "Bassoon", Clef::Bass, 70, 34, 75},
        {"soprano", "Soprano", Clef::Treble, 52, 60, 81},
        {"alto", "Alto", Clef::Treble, 52, 53, 74},
        {"tenor", "Tenor", Clef::Treble8Below, 52, 48, 69, 1},
        {"bass", "Bass", Clef::Bass, 52, 40, 64},
        {"piano", "Piano", Clef::Treble, 0, 21, 108, 0, true},
        {"violin", "Violin", Clef::Treble, 40, 55, 100},
        {"viola", "Viola", Clef::Alto, 41, 48, 88},
        {"cello", "Cello", Clef::Bass, 42, 36, 76},
        {"doublebass", "Double Bass", Clef::Bass, 43, 28, 67, 1},
    };
    return list;
}

std::vector<Instrument> findInstruments(const std::string& text)
{
    const auto lower = [](std::string s) {
        for (char& c : s) {
            if (c >= 'A' && c <= 'Z')
                c += 'a' - 'A';
        }
        return s;
    };
    const std::string wanted = lower(text);
    std::vector<Instrument> startsWith;
    std::vector<Instrument> contains;
    for (const Instrument& instrument : allInstruments()) {
        const size_t at = lower(instrument.name).find(wanted);
        if (at != std::string::npos)
            (at == 0 ? startsWith : contains).push_back(instrument);
    }
    startsWith.insert(startsWith.end(), contains.begin(), contains.end());
    return startsWith;
}

const Instrument* instrumentById(const std::string& id)
{
    const auto it = std::ranges::find(allInstruments(), id, &Instrument::id);
    return it == allInstruments().end() ? nullptr : &*it;
}

} // namespace toccata
