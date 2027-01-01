#pragma once
#include "model/score.h"

// Markings as things of their own, which can be chosen, moved to another note and moved away from their
// standard height.

namespace toccata {

// Which marking. Its place stands for it, because there is one of a kind at each.
struct MarkRef {
    enum Kind {
        Dynamic, Hairpin, Chord, Lyric, Sign, Tempo, Rehearsal, Ottava, Pedal, Text, Fingering,
        BarText // for everybody
    };
    Kind kind = Dynamic;
    int staff = 0; // 0 for a tempo, a rehearsal mark or a text for everybody
    int voice = 0; // of lyrics, signs and fingerings; otherwise 0
    Moment at;
    unsigned sign = 0; // the Articulation, for a sign. The verse, from 0, for a lyric.

    bool forEverybody() const { return kind == Tempo || kind == Rehearsal || kind == BarText; }
    // Whether it can go up and down. A tremolo, an arpeggio and a glissando belong to the note itself.
    bool hasHeight() const { return kind != Sign || !(sign & fixedSigns); }
    friend bool operator==(const MarkRef&, const MarkRef&) = default;
};

// Those that start in a range, from left to right. Tempos and rehearsal marks belong to every staff.
std::vector<MarkRef> marksIn(const Score& score, const Range& range);
bool markExists(const Score& score, const MarkRef& mark);
// "Dynamic mf", "Lyric glo-".
std::string describeMark(const Score& score, const MarkRef& mark);

// "Tremolo with 3 strokes", for an Articulation.
std::string nameOfSign(unsigned sign);

// How far it is above its standard height, in steps of half a staff space.
int liftOf(const Score& score, const MarkRef& mark);
Score withLift(const Score& score, const MarkRef& mark, int lift);
// "at its standard height", "1.5 spaces higher".
std::string describeLift(int lift);

// Whether it can belong to what is at another moment.
bool canMoveMark(const Score& score, const MarkRef& mark, Moment to);
// The nearest moment before or after it where it can go. `voice` says whose notes count.
std::optional<Moment> nextPlace(const Score& score, const MarkRef& mark, int voice, bool forward);
// Moves it there. If there is one of its kind, they trade places. It keeps its lift.
Score withMarkMoved(const Score& score, const MarkRef& mark, Moment to);
Score withoutMark(const Score& score, const MarkRef& mark);

} // namespace toccata
