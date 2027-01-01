#pragma once
#include "model/fraction.h"
#include "model/pitch.h"

#include <cstdint>
#include <map>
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

enum Articulation : unsigned {
    Staccato = 1, Tenuto = 2, Accent = 4, Marcato = 8, Fermata = 16,
    // Ornaments. A mordent goes down and has a stroke through it; a short trill goes up.
    Trill = 32, Turn = 64, InvertedTurn = 128, Mordent = 256, ShortTrill = 512,
    // Strokes through the stem: the note is repeated in eighths, sixteenths or thirty-seconds.
    Tremolo1 = 1 << 10, Tremolo2 = 1 << 11, Tremolo3 = 1 << 12,
    Arpeggio = 1 << 13, ArpeggioUp = 1 << 14, ArpeggioDown = 1 << 15,
    Glissando = 1 << 16, // a line to the next note
    BreathMark = 1 << 17, Caesura = 1 << 18, // after the note
    // Playing techniques. Stopped is a plus sign: for strings, it is pizzicato with the left hand.
    DownBow = 1 << 19, UpBow = 1 << 20, Harmonic = 1 << 21, Stopped = 1 << 22, SnapPizzicato = 1 << 23
};
constexpr unsigned ornaments = Trill | Turn | InvertedTurn | Mordent | ShortTrill;
constexpr unsigned tremolos = Tremolo1 | Tremolo2 | Tremolo3;
constexpr unsigned arpeggios = Arpeggio | ArpeggioUp | ArpeggioDown;
constexpr unsigned breaths = BreathMark | Caesura;
constexpr unsigned techniques = DownBow | UpBow | Harmonic | Stopped | SnapPizzicato;
constexpr unsigned everySign = (1u << 24) - 1;
// These belong to the note itself and have no height of their own.
constexpr unsigned fixedSigns = tremolos | arpeggios | Glissando;
// The signs that one sign takes the place of, with itself: a note has one ornament at most.
constexpr unsigned groupOf(unsigned sign)
{
    for (unsigned group : {ornaments, tremolos, arpeggios, breaths, unsigned(DownBow | UpBow)}) {
        if (sign & group)
            return group;
    }
    return sign;
}

// The notes of a triplet sound for two thirds of their written length, those of a quintuplet for four fifths.
constexpr int normalCount(int notes) { return notes == 3 ? 2 : 4; }
constexpr int mostVerses = 8;

// A small note or chord before a note. It takes no time of its own in the bar.
struct Grace {
    std::vector<Note> notes; // sorted from low to high
    NoteValue value = NoteValue::Eighth;
    bool slash = false; // played as short as possible
};

// A note, chord or rest.
struct Event {
    Id id = 0;
    Duration duration;       // as written
    std::vector<Note> notes; // empty for a rest, otherwise sorted from low to high
    // The notes of one triplet, or a group like it, stand together and share this ID. Its whole length is
    // always a multiple of a 64th.
    Id triplet = 0;
    // Only notes and chords have these.
    unsigned articulations = 0;
    bool slurStart = false; // in one voice, slurs do not overlap
    bool slurEnd = false;
    // One syllable. "glo-" goes on in the next one; "_" holds the last one for this note too.
    std::string lyric = {};
    std::vector<Grace> graces = {}; // before it, in order
    // How far markings are above their standard height, in steps of half a staff space.
    int lyricLift = 0;
    std::map<unsigned, int> lifts = {}; // by Articulation; those at their standard height are left out
    int tupletNotes = 3; // what kind of group `triplet` is: 3 for a triplet, 5 for a quintuplet
    std::vector<std::string> verses = {}; // the syllables of the second verse and on; the last is not empty
    std::string fingering = {}; // "1", or "1+3" from the lowest note up
    int fingeringLift = 0;
    // Accidentals above and below the ornament, for the notes that it adds. None means as in the key.
    std::optional<int> ornamentAbove = {};
    std::optional<int> ornamentBelow = {};

    int verseCount() const { return verses.empty() ? !lyric.empty() : int(verses.size()) + 1; }
    std::string lyricOf(int verse) const
    {
        return verse == 0 ? lyric : verse <= int(verses.size()) ? verses[size_t(verse) - 1] : std::string();
    }
    void setLyric(int verse, const std::string& text)
    {
        if (verse == 0) {
            lyric = text;
        } else {
            if (int(verses.size()) < verse)
                verses.resize(size_t(verse));
            verses[size_t(verse) - 1] = text;
        }
        while (!verses.empty() && verses.back().empty())
            verses.pop_back();
        if (verseCount() == 0)
            lyricLift = 0;
    }

    int liftOf(unsigned articulation) const
    {
        const auto found = lifts.find(articulation);
        return found == lifts.end() ? 0 : found->second;
    }
    void setLift(unsigned articulation, int lift)
    {
        if (lift)
            lifts[articulation] = lift;
        else
            lifts.erase(articulation);
    }
    bool isRest() const { return notes.empty(); }
    Fraction ratio() const { return triplet ? Fraction(normalCount(tupletNotes), tupletNotes) : Fraction(1); }
    Fraction length() const { return duration.length() * ratio(); }
};

// Either no events, which is a whole-bar rest, or events that fill the bar exactly.
struct Voice {
    std::vector<Event> events;
};

// How many octaves the music sounds above what is on the page: 1 for "8va", -2 for "15mb". 0 for another text.
int octavesOf(const std::string& ottava);

// Something at a place in a bar, whether or not a note starts there.
struct Mark {
    enum Kind { Chord, Dynamic, Crescendo, Diminuendo, Ottava, Pedal, Text };
    Kind kind = Chord;
    Fraction at;
    std::string text = {}; // "Bbm7", "mf", "8va", "pizz."
    Fraction length = 0;   // of a hairpin, an 8va line or a pedal, which can go past the barline
    int lift = 0;          // above its standard height, in steps of half a staff space

    bool isHairpin() const { return kind == Crescendo || kind == Diminuendo; }
    bool hasLength() const { return isHairpin() || kind == Ottava || kind == Pedal; }
    friend bool operator==(const Mark&, const Mark&) = default;
};

enum class Clef { Treble, Treble8Below, Alto, Tenor, Bass };

// From here on, the staff has another clef.
struct ClefChange {
    Fraction at;
    Clef clef = Clef::Treble;

    friend bool operator==(const ClefChange&, const ClefChange&) = default;
};

// One bar of one staff.
struct Bar {
    std::vector<Voice> voices{Voice{}}; // up to four; the last one has events unless it is the only one
    std::vector<Mark> marks = {};       // by place
    std::vector<ClefChange> clefs = {}; // by place
};

constexpr int maxVoices = 4;
constexpr int mostLift = 40; // how far a marking can go from its standard height

// Signs that send the player somewhere else. Segno and Coda stand at the start of a bar, the others at its end.
enum Sign : unsigned { Segno = 1, Coda = 2, ToCoda = 4, Fine = 8 };
enum class Jump { None, DaCapo, DaCapoAlFine, DaCapoAlCoda, DalSegno, DalSegnoAlFine, DalSegnoAlCoda };

// What all staves share for one bar.
struct BarInfo {
    int beats = 4;
    int beatUnit = 4;
    int fifths = 0;     // of the key at concert pitch
    double tempo = 0;   // quarters per minute from here on; 0 for no change. Bar 1 always has one.
    std::string tempoText = {}; // "Allegro"
    bool rehearsal = false;     // has a rehearsal mark; its letter follows from the order
    Fraction shorter = 0;       // its length if that is less than the time signature says; otherwise 0
    bool pickup = false;        // a shorter bar that starts late: it has no number and its beats count to its end
    bool repeatStart = false;
    int repeatEnd = 0;          // how often the music before this bar's end is played; 0 for no sign
    unsigned endings = 0;       // bit 0 for the first ending. Bars next to each other with the same ones share a bracket.
    unsigned signs = 0;         // Sign
    Jump jump = Jump::None;     // after this bar
    int tempoLift = 0;          // above the standard height, in steps of half a staff space
    int rehearsalLift = 0;
    std::string text = {};      // above the bar, for everybody
    int textLift = 0;

    Fraction length() const { return shorter > Fraction(0) ? shorter : fullLength(); }
    Fraction fullLength() const { return {beats, beatUnit}; }
    // Only the time and key signature, as for a bar that is added next to this one.
    BarInfo plain() const { return {beats, beatUnit, fifths}; }
    bool isValid() const;
    bool sameTime(const BarInfo& o) const { return beats == o.beats && beatUnit == o.beatUnit; }
    // Where the beats start, for beams and for splitting notes: 0, 3/8 in 6/8.
    std::vector<Fraction> beatStarts() const;

    friend bool operator==(const BarInfo&, const BarInfo&) = default;
};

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

struct Moment;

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
    // As musicians count: a pickup bar at the start is 0, and one further on belongs to the bar before it.
    int barNumber(int bar) const;
    std::optional<int> barWithNumber(int number) const;
    std::string barName(int bar) const; // "bar 3" or "the pickup bar"

    // The clef that a note at a moment has, and the clef just before that.
    Clef clefAt(int staff, const Moment& at) const;
    Clef clefBefore(int staff, const Moment& at) const;
    // The octaves that an 8va line or the like takes off the page there.
    int octavesAt(int staff, const Moment& at) const;
    // The staff position of the middle line there, in terms of written() pitches.
    int middleLineAt(int staff, const Moment& at) const;
    int middleLineWith(int staff, Clef clef) const;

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
// Notes in braces are a triplet, or after "5:" a quintuplet. Parentheses are slurs, and <D5 E5> are grace notes.
std::string describeStaff(const Score& score, int staff, int voice = 0);

} // namespace toccata
