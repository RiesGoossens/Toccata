#include "model/pitch.h"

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

Pitch transposeDiatonic(const Pitch& pitch, int steps, int fifths)
{
    const int target = pitch.diatonic() + steps;
    if (steps % 7 == 0)
        return Pitch::fromDiatonic(target, pitch.alter);
    const int againstKey = pitch.alter - keyAlter(fifths, pitch.step);
    return Pitch::fromDiatonic(target, keyAlter(fifths, Pitch::stepOf(target)) + againstKey);
}

} // namespace toccata
