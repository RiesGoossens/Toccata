#pragma once
#include "model/score.h"

#include <vector>

namespace toccata {

struct PlayedNote {
    double start = 0; // seconds
    double end = 0;
    int staff = 0;
    int key = 60; // MIDI
};

// A score as timed notes. Tied notes sound as one.
struct Sequence {
    std::vector<PlayedNote> notes; // by start time
    std::vector<int> programs;     // MIDI program of each staff
    double length = 0;             // when the last note ends

    std::vector<double> barStart;  // seconds; one extra entry for the end of the last bar
    std::vector<Fraction> barLength;

    double timeAt(Moment at) const;
    Moment momentAt(double seconds) const;
};

Sequence makeSequence(const Score& score, Moment from = {});

} // namespace toccata
