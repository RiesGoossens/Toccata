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

enum Articulation : unsigned { Staccato = 1, Tenuto = 2, Accent = 4, Marcato = 8, Fermata = 16 };

// A note, chord or rest.
struct Event {
    Id id = 0;
    Duration duration;       // as written
    std::vector<Note> notes; // empty for a rest, otherwise sorted from low to high
    // The notes of one triplet stand together and share this ID. They sound for two thirds of their
    // written length. A triplet's whole length is always a multiple of a 64th.
    Id triplet = 0;
    // Only notes and chords have these.
    unsigned articulations = 0;
    bool slurStart = false; // in one voice, slurs do not overlap
    bool slurEnd = false;
    // One syllable. "glo-" goes on in the next one; "_" holds the last one for this note too.
    std::string lyric = {};

    bool isRest() const { return notes.empty(); }
    Fraction length() const { return triplet ? duration.length() * Fraction(2, 3) : duration.length(); }
};

// Either no events, which is a whole-bar rest, or events that fill the bar exactly.
struct Voice {
    std::vector<Event> events;
};

// Something at a place in a bar, whether or not a note starts there.
struct Mark {
    enum Kind { Chord, Dynamic, Crescendo, Diminuendo };
    Kind kind = Chord;
    Fraction at;
    std::string text = {}; // "Bbm7", "mf"
    Fraction length = 0;   // of a crescendo or diminuendo, which can go past the barline

    bool isHairpin() const { return kind == Crescendo || kind == Diminuendo; }
    friend bool operator==(const Mark&, const Mark&) = default;
};

// One bar of one staff.
struct Bar {
    std::vector<Voice> voices{Voice{}}; // up to four; the last one has events unless it is the only one
    std::vector<Mark> marks = {};       // by place
};

constexpr int maxVoices = 4;

// What all staves share for one bar.
struct BarInfo {
    int beats = 4;
    int beatUnit = 4;
    int fifths = 0;     // of the key at concert pitch
    double tempo = 0;   // quarters per minute from here on; 0 for no change. Bar 1 always has one.
    std::string tempoText = {}; // "Allegro"
    bool rehearsal = false;     // has a rehearsal mark; its letter follows from the order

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
    // How far notes are written above their sound: 1 step and 2 semitones for a clarinet in B flat.
    int writtenSteps = 0;
    int writtenSemitones = 0;
    bool twoStaves = false;  // a second staff with a bass clef, as for piano

    bool canPlay(const Pitch& p) const { return p.midi() >= lowestMidi && p.midi() <= highestMidi; }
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
    bool concertPitch = false; // show transposing instruments as they sound
    Id nextId = 1;

    int barCount() const { return int(barInfo.size()); }
    int staffCount() const { return int(staves.size()); }
    const Bar& bar(int staff, int bar) const { return *staves[staff]->bars[bar]; }

    // Whether both are the very same version. Compares pointers, so it is quick.
    bool isSameVersion(const Score& other) const;
    // "Violin", or "Piano, left hand".
    std::string staffName(int staff) const;

    // Pitches are stored as they sound. These go to and from what is on the page.
    Pitch written(int staff, int bar, const Pitch& sounding) const;
    Pitch sounding(int staff, int bar, const Pitch& written) const;
    int writtenFifths(int staff, int bar) const;

    double tempoAt(int bar) const;
    // "A", "B", ... "Z", "AA". Empty if the bar has no rehearsal mark.
    std::string rehearsalMark(int bar) const;

private:
    struct Interval {
        int steps;
        int semitones;
    };
    Interval transposition(int staff, int bar) const;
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
    std::optional<int> voice = {}; // only this one; otherwise all, with chord symbols and dynamics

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

// The start and end of the triplet that contains `at`.
std::optional<std::pair<Fraction, Fraction>> tripletAt(const Score& score, int staff, int voice, Moment at);

std::optional<Moment> nextMoment(const Score& score, int staff, int voice, Moment from);
std::optional<Moment> previousMoment(const Score& score, int staff, int voice, Moment from);

// Moves forward by a length of time, crossing barlines. May end at the start of the bar after the last.
Moment advance(const Score& score, Moment from, Fraction length);
Fraction distance(const Score& score, Moment from, Moment to);

// Musical content of one staff as text, for tests and debugging:
// "C5/4 D5/4 r/2 | [C4 E4]/1 | -", where "-" is a whole-bar rest and "~" a tie.
// Notes in braces are a triplet, and parentheses are slurs.
std::string describeStaff(const Score& score, int staff, int voice = 0);

} // namespace toccata
