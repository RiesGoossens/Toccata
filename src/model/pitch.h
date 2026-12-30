#pragma once
#include <optional>
#include <string>

namespace toccata {

// A spelled pitch: C sharp and D flat are different pitches with the same MIDI number.
struct Pitch {
    int step = 0;   // 0 = C ... 6 = B
    int alter = 0;  // -1 flat, +1 sharp
    int octave = 4; // C4 is middle C

    // Position on an endless staff, counting lines and spaces.
    int diatonic() const { return octave * 7 + step; }
    int midi() const;
    std::string name() const; // "C5", "F#4", "Bb3"

    static std::optional<Pitch> fromName(const std::string& name); // the reverse of name()
    static Pitch fromDiatonic(int diatonic, int alter = 0);
    // The position of a step that is nearest to another position: at most three steps away.
    static int nearest(int position, int step)
    {
        const int up = stepOf(step - position);
        return position + (up > 3 ? up - 7 : up);
    }
    static int stepOf(int diatonic) { return ((diatonic % 7) + 7) % 7; }

    friend bool operator==(const Pitch&, const Pitch&) = default;
};

// Sharps or flats that a key signature puts on a step. `fifths` is +2 for D major, -1 for F major.
int keyAlter(int fifths, int step);

// Moves by `steps` scale steps. Whole octaves are exact; other distances stay in the key,
// and a note that was raised or lowered against the key keeps that difference.
Pitch transposeDiatonic(const Pitch& pitch, int steps, int fifths);

// Moves by semitones and chooses a spelling that suits the key and the direction.
Pitch transposeSemitones(const Pitch& pitch, int semitones, int fifths);

// Moves by an exact interval, such as 4 steps and 7 semitones for a fifth. Respells what would need
// more than two sharps or flats.
Pitch transposeBy(const Pitch& pitch, int steps, int semitones);

} // namespace toccata
