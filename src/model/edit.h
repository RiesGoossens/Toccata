#pragma once
#include "model/score.h"

#include <functional>

// Edits. Each takes a score and returns a new one; none of them can leave a bar with the wrong length
// or a triplet that does not add up.

namespace toccata {

struct NewNote {
    Pitch pitch;
    bool tiedToNext = false;
};

// Adds empty bars, copying the last bar's time and key signature, until there are `count`.
Score withBarCount(const Score& score, int count);

// Writes a note, chord or rest (no notes) over whatever is there. Adds bars as needed and splits
// at barlines, tying the pieces. Anything cut short is filled up with rests, and a triplet that is
// cut is broken up.
Score writeEvent(const Score& score, int staff, int voice, Moment at, Fraction length,
                 const std::vector<NewNote>& notes);

struct Written {
    Score score;
    Moment end; // where the new note stops
};
// Writes a note, chord or rest as it is typed. Inside a triplet it becomes part of the triplet.
// With `tuplet` 3 or 5, elsewhere, it starts a new triplet or quintuplet that has room for so many of its
// kind; nullopt if that does not fit in the bar. 0 is a normal note.
std::optional<Written> writeNote(const Score& score, int staff, int voice, Moment at, Duration duration,
                                 int tuplet, const std::vector<NewNote>& notes);

// When a note is cut in two: what the part after the cut keeps, without IDs, and the part before it, tied
// to the rest.
Event continuation(Event event);
Event beginning(Event event);

// Gives the event at a moment another length. It keeps its notes, articulations and lyric.
Score withLength(const Score& score, int staff, int voice, Moment at, Duration duration);

// Turns a note into the first of a triplet that is as long as the note was, or a triplet back into
// one note. The same for a quintuplet, with 5 notes; a group of another size changes to this one.
// nullopt if there is no note value for it.
std::optional<Score> toggleTriplet(const Score& score, int staff, int voice, Moment at, int notes = 3);

// The range made long enough to hold only whole triplets, because part of one cannot be copied.
Range wholeTriplets(const Score& score, Range range);

// Copies `source` over what is at `to`, for all its voices and staves. The copy gets its own IDs.
// Staves that would fall below the last one are left out. Triplets are copied whole.
// A range of one voice goes to `toVoice`, or else to the same voice.
Score copyRange(const Score& score, const Range& source, int toStaff, Moment to, std::optional<int> toVoice = {});
// The same, from another score or an older version.
Score pasteRange(const Score& score, const Score& from, const Range& source, int toStaff, Moment to,
                 std::optional<int> toVoice = {});
// Where a copy to `to` really starts: at the start of a triplet, if it is in one.
Moment pastePlace(const Score& score, int staff, int moreStaves, std::optional<int> voice, Moment to);

// Turns everything in a range into rests.
Score clearRange(const Score& score, const Range& range);

// Adds empty bars before `bar`, or removes bars, on every staff. One bar always remains.
Score insertBars(const Score& score, int bar, int count);
Score removeBars(const Score& score, int first, int end);

// Changes the key signature of the bars from `first` up to `end`. The notes keep their pitch.
Score withKey(const Score& score, int first, int end, int fifths);

// Changes the time signature of the bars from `first` up to `end` and moves the barlines. Notes keep
// their pitch and length; those that now cross a barline are split and tied. The number of bars can change.
Score withTime(const Score& score, int first, int end, int beats, int beatUnit);

// Gives a staff another clef from a moment on, up to `end` or else to the next change. Without a clef,
// takes changes away. The notes keep their pitch.
Score withClef(const Score& score, int staff, Moment at, std::optional<Moment> end, std::optional<Clef> clef);

// Adds a pickup bar at the start, or makes it longer or shorter at its front. Length 0 removes it, or
// if it has music, makes it a whole bar. nullopt if the music does not fit.
std::optional<Score> withPickup(const Score& score, Fraction length);

// Removes ties that do not lead to the same pitch, and slurs without a start or an end.
Score withoutBrokenTies(const Score& score);

// Ties the event at a moment to the next one where they share pitches, or removes the ties.
// nullopt if there is nothing to tie.
std::optional<Score> toggleTie(const Score& score, int staff, int voice, Moment at);

// Changes every pitch in a range.
Score mapPitches(const Score& score, const Range& range,
                 const std::function<Pitch(const Pitch&, const BarInfo&)>& change);

// Changes every note and chord that starts in a range, but not its length or pitches.
Score mapNotes(const Score& score, const Range& range, const std::function<void(Event&, int voice, Moment)>& change);

// Changes the marks of one bar.
Score mapMarks(const Score& score, int staff, int bar, const std::function<void(std::vector<Mark>&)>& change);

// Changes the notes of the event at a moment, including everything tied to it. The bar is the event's.
Score mapTiedEvent(const Score& score, int staff, int voice, Moment at,
                   const std::function<Pitch(const Pitch&, int bar)>& change);

// Adds a note to the chord at a moment, including everything tied to it.
Score addToChord(const Score& score, int staff, int voice, Moment at, const Pitch& pitch);

// The accidental that a new note on this written staff position would have on the page: the last one
// written there earlier in the bar, or else the key signature.
int alterInForce(const Score& score, int staff, Moment at, int writtenDiatonic);

} // namespace toccata
