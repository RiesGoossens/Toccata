#pragma once
#include "model/score.h"

#include <functional>

// Edits. Each takes a score and returns a new one; none of them can leave a bar with the wrong length.

namespace toccata {

struct NewNote {
    Pitch pitch;
    bool tiedToNext = false;
};

// Adds empty bars, copying the last bar's time and key signature, until there are `count`.
Score withBarCount(const Score& score, int count);

// Writes a note, chord or rest (no notes) over whatever is there. Adds bars as needed and splits
// at barlines, tying the pieces. Anything cut short is filled up with rests.
Score writeEvent(const Score& score, int staff, int voice, Moment at, Fraction length,
                 const std::vector<NewNote>& notes);

// Copies `source` over what is at `to`, for all voices. The copy gets its own IDs.
Score copyRange(const Score& score, const Range& source, int toStaff, Moment to);

// Changes every pitch in a range.
Score mapPitches(const Score& score, const Range& range,
                 const std::function<Pitch(const Pitch&, const BarInfo&)>& change);

// Changes the notes of the event at a moment, including everything tied to it.
Score mapTiedEvent(const Score& score, int staff, int voice, Moment at,
                   const std::function<Pitch(const Pitch&, const BarInfo&)>& change);

// Adds a note to the chord at a moment, including everything tied to it.
Score addToChord(const Score& score, int staff, int voice, Moment at, const Pitch& pitch);

// The accidental that a new note on this staff position would have on the page: the last one
// written there earlier in the bar, or else the key signature.
int alterInForce(const Score& score, int staff, Moment at, int diatonic);

} // namespace toccata
