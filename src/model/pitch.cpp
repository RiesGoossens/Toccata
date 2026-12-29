#include "model/pitch.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>

namespace toccata {

int Pitch::midi() const
{
    static constexpr int semitones[7] = {0, 2, 4, 5, 7, 9, 11};
    return (octave + 1) * 12 + semitones[step] + alter;
}

std::string Pitch::name() const
{
    std::string s(1, "CDEFGAB"[step]);
    s.append(std::abs(alter), alter < 0 ? 'b' : '#');
    return s + std::to_string(octave);
}

std::optional<Pitch> Pitch::fromName(const std::string& name)
{
    const size_t step = name.empty() ? std::string::npos : std::string("CDEFGAB").find(name[0]);
    if (step == std::string::npos)
        return std::nullopt;
    Pitch p{int(step), 0, 0};
    size_t i = 1;
    for (; i < name.size() && (name[i] == '#' || name[i] == 'b'); ++i)
        p.alter += name[i] == '#' ? 1 : -1;
    const char* end = name.data() + name.size();
    const auto [stop, error] = std::from_chars(name.data() + i, end, p.octave);
    if (error != std::errc() || stop != end || p.octave < -2 || p.octave > 11 || p.name() != name)
        return std::nullopt;
    return p;
}

Pitch Pitch::fromDiatonic(int diatonic, int alter)
{
    const int step = stepOf(diatonic);
    return {step, alter, (diatonic - step) / 7};
}

int keyAlter(int fifths, int step)
{
    static constexpr int sharpOrder[7] = {3, 0, 4, 1, 5, 2, 6}; // F C G D A E B
    for (int i = 0; i < std::abs(fifths) && i < 7; ++i) {
        if (sharpOrder[fifths > 0 ? i : 6 - i] == step)
            return fifths > 0 ? 1 : -1;
    }
    return 0;
}

Pitch transposeSemitones(const Pitch& pitch, int semitones, int fifths)
{
    const int target = pitch.midi() + semitones;
    Pitch best;
    int bestCost = 1000;
    for (int d = pitch.diatonic() - 14; d <= pitch.diatonic() + 14; ++d) {
        for (int alter = -1; alter <= 1; ++alter) {
            const Pitch p = Pitch::fromDiatonic(d, alter);
            if (p.midi() != target)
                continue;
            // Notes of the key first, then plain notes, then sharps going up and flats going down.
            int cost = alter == keyAlter(fifths, p.step) ? 0 : alter == 0 ? 1 : (alter > 0) == (semitones > 0) ? 2 : 3;
            if (alter != 0 && cost > 0 && (p.step == 2 || p.step == 6) == (alter > 0) && (p.step == 0 || p.step == 2 || p.step == 3 || p.step == 6))
                cost += 5; // E sharp, B sharp, C flat, F flat
            if (cost < bestCost) {
                bestCost = cost;
                best = p;
            }
        }
    }
    return best;
}

Pitch transposeDiatonic(const Pitch& pitch, int steps, int fifths)
{
    const int target = pitch.diatonic() + steps;
    if (steps % 7 == 0)
        return Pitch::fromDiatonic(target, pitch.alter);
    const int againstKey = pitch.alter - keyAlter(fifths, pitch.step);
    // There is no triple sharp or flat.
    return Pitch::fromDiatonic(target, std::clamp(keyAlter(fifths, Pitch::stepOf(target)) + againstKey, -2, 2));
}

Pitch transposeBy(const Pitch& pitch, int steps, int semitones)
{
    const int target = pitch.midi() + semitones;
    int diatonic = pitch.diatonic() + steps;
    int alter = target - Pitch::fromDiatonic(diatonic).midi();
    while (std::abs(alter) > 2) {
        diatonic += alter > 0 ? 1 : -1;
        alter = target - Pitch::fromDiatonic(diatonic).midi();
    }
    return Pitch::fromDiatonic(diatonic, alter);
}

} // namespace toccata
