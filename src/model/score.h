#pragma once
#include "model/fraction.h"
#include "model/pitch.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

// The score is a value that is never changed in place. An edit builds a new Score that shares
// every untouched bar and staff with the old one, so keeping old versions for undo is cheap and
// playback can read one version while the user edits the next.

namespace toccata {

using Id = uint64_t;

enum class NoteValue { Whole, Half, Quarter, Eighth, Sixteenth, ThirtySecond, SixtyFourth };

struct Duration {
    NoteValue value = NoteValue::Quarter;
    int dots = 0;

    Fraction length() const;
    // The single note value with this exact length, if there is one (up to two dots).
    static std::optional<Duration> fromLength(Fraction length);

    friend bool operator==(const Duration&, const Duration&) = default;
};

// What a notehead stands for. Drum hits and string/fret positions become further alternatives.
using NoteContent = std::variant<Pitch>;

struct Note {
    Id id = 0;
    NoteContent content;
    bool tiedToNext = false;

    const Pitch& pitch() const { return std::get<Pitch>(content); }
};

// A note, chord or rest.
struct Event {
    Id id = 0;
    Duration duration;
    std::vector<Note> notes; // empty for a rest, otherwise sorted from low to high

    bool isRest() const { return notes.empty(); }
};

// Either no events, which is a whole-bar rest, or events that fill the bar exactly.
struct Voice {
    std::vector<Event> events;
};

// One bar of one staff.
struct Bar {
    std::vector<Voice> voices{Voice{}};
};

// What all staves share for one bar.
struct BarInfo {
    int beats = 4;
    int beatUnit = 4;
    int fifths = 0;

    Fraction length() const { return {beats, beatUnit}; }
    bool isValid() const;
    bool sameTime(const BarInfo& o) const { return beats == o.beats && beatUnit == o.beatUnit; }
    // Where the beats start, for beams and for splitting notes: 0, 3/8 in 6/8.
    std::vector<Fraction> beatStarts() const;

    friend bool operator==(const BarInfo&, const BarInfo&) = default;
};

enum class Clef { Treble, Treble8Below, Alto, Bass };

// The written staff position (see Pitch::diatonic) of the middle line.
int middleLine(Clef clef);

struct Instrument {
    std::string id;
    std::string name;
    Clef clef = Clef::Treble;
    int midiProgram = 0;
    int lowestMidi = 0; // comfortable sounding range
    int highestMidi = 127;
    int writtenOctaves = 0;  // how far notes are written above their sound; 1 for double bass
    bool twoStaves = false;  // a second staff with a bass clef, as for piano

    // Where a sounding pitch goes on the staff, and back.
    int staffPosition(const Pitch& p) const { return p.diatonic() + 7 * writtenOctaves; }
    int soundingPosition(int staffPosition) const { return staffPosition - 7 * writtenOctaves; }
    Pitch written(Pitch p) const
    {
        p.octave += writtenOctaves;
        return p;
    }
    friend bool operator==(const Instrument&, const Instrument&) = default;
};

using BarPtr = std::shared_ptr<const Bar>;

struct Staff {
    Id id = 0;
    Id part = 0; // staves of one player, such as a piano's two, share a part
    Instrument instrument; // with this staff's own clef
    std::vector<BarPtr> bars;
};

using StaffPtr = std::shared_ptr<const Staff>;

struct Score {
    std::string title;
    std::string composer;
    std::vector<BarInfo> barInfo;
    std::vector<StaffPtr> staves;
    double quartersPerMinute = 100;
    Id nextId = 1;

    int barCount() const { return int(barInfo.size()); }
    int staffCount() const { return int(staves.size()); }
    const Bar& bar(int staff, int bar) const { return *staves[staff]->bars[bar]; }

    // Whether both are the very same version. Compares pointers, so it is quick.
    bool isSameVersion(const Score& other) const;
    // "Violin", or "Piano, left hand".
    std::string staffName(int staff) const;
};

// A moment in one bar. `offset` is measured from the start of the bar.
struct Moment {
    int bar = 0;
    Fraction offset;

    friend bool operator==(const Moment&, const Moment&) = default;
    friend std::strong_ordering operator<=>(const Moment&, const Moment&) = default;
};

// A stretch of music from `start` up to but not including `end`, on one or more staves.
struct Range {
    int staff = 0; // the first staff
    Moment start;
    Moment end;
    int moreStaves = 0; // how many staves below it are included

    int lastStaff() const { return staff + moreStaves; }

    friend bool operator==(const Range&, const Range&) = default;
};

// A key signature from "D", "Bb", "F#m" or "C minor", as sharps (positive) or flats (negative).
std::optional<int> keyFromText(const std::string& text);
// A time signature from "3/4". The key signature is left at C major.
std::optional<BarInfo> timeFromText(const std::string& text);

// Several of the same instrument are numbered: "Violin 1", "Violin 2".
Score makeScore(const std::vector<Instrument>& instruments, int bars, const BarInfo& info = {});
Instrument violin();
Instrument viola();

// The event that starts at or contains `at`; nullptr in a whole-bar rest or past the end.
const Event* eventAt(const Score& score, int staff, int voice, Moment at, Fraction* startsAt = nullptr);

std::optional<Moment> nextMoment(const Score& score, int staff, int voice, Moment from);
std::optional<Moment> previousMoment(const Score& score, int staff, int voice, Moment from);

// Moves forward by a length of time, crossing barlines. May end at the start of the bar after the last.
Moment advance(const Score& score, Moment from, Fraction length);
Fraction distance(const Score& score, Moment from, Moment to);

// Musical content of one staff as text, for tests and debugging:
// "C5/4 D5/4 r/2 | [C4 E4]/1 | -", where "-" is a whole-bar rest and "~" a tie.
std::string describeStaff(const Score& score, int staff, int voice = 0);

} // namespace toccata
