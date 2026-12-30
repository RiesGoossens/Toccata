#pragma once
#include "model/score.h"

#include <vector>

namespace toccata {

struct PlayedNote {
    double start = 0; // seconds
    double end = 0;
    int staff = 0;
    int voice = 0;
    int key = 60; // MIDI
    float loudness = 0.7f; // up to 1
    bool slurred = false;  // goes on into the next note without a gap
};

// A score as timed notes. Tied notes sound as one.
struct Sequence {
    std::vector<PlayedNote> notes; // by start time
    std::vector<int> programs;     // MIDI program of each staff
    double length = 0;             // when the last note ends

    // The bars as they sound, one after the other. With repeats, a bar can come more than once.
    std::vector<int> order;
    std::vector<double> barStart; // seconds; one extra entry for the end of the last one
    std::vector<Fraction> barLength;

    // The first time that a moment comes by.
    double timeAt(Moment at) const;
    Moment momentAt(double seconds) const;
};

// Plays repeats, endings and signs such as D.C. al Fine. A bar that these leave out, such as one after
// the last Fine, can still be the start: then everything is played as it stands.
Sequence makeSequence(const Score& score, Moment from = {});

} // namespace toccata
