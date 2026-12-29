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
};

enum class Clef { Treble, Alto };

// The staff position (see Pitch::diatonic) of the middle line.
int middleLine(Clef clef);

struct Instrument {
    std::string name;
    Clef clef = Clef::Treble;
    int midiProgram = 0;
    int lowestMidi = 0; // comfortable sounding range
    int highestMidi = 127;
};

using BarPtr = std::shared_ptr<const Bar>;

struct Staff {
    Id id = 0;
    Instrument instrument;
    std::vector<BarPtr> bars;
};

using StaffPtr = std::shared_ptr<const Staff>;

struct Score {
    std::vector<BarInfo> barInfo;
    std::vector<StaffPtr> staves;
    double quartersPerMinute = 100;
    Id nextId = 1;

    int barCount() const { return int(barInfo.size()); }
    int staffCount() const { return int(staves.size()); }
    const Bar& bar(int staff, int bar) const { return *staves[staff]->bars[bar]; }
};

// A moment in one bar. `offset` is measured from the start of the bar.
struct Moment {
    int bar = 0;
    Fraction offset;

    friend bool operator==(const Moment&, const Moment&) = default;
    friend std::strong_ordering operator<=>(const Moment&, const Moment&) = default;
};

// A stretch of one staff, from `start` up to but not including `end`.
struct Range {
    int staff = 0;
    Moment start;
    Moment end;

    friend bool operator==(const Range&, const Range&) = default;
};

Score makeScore(const std::vector<Instrument>& instruments, int bars);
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
