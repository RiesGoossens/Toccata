#pragma once
#include "model/marks.h"
#include "model/score.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

// Turns a score into positioned symbols and lines. Everything is measured in staff spaces (the
// distance between two staff lines), with y growing downward.

namespace toccata {

struct Point {
    double x = 0;
    double y = 0;
};

// What something is drawn in: 0 is ink, 1 to 3 are the colours of the second to the fourth voice.
using Tone = int;
constexpr Tone warningTone = 4; // a note that the instrument cannot play

// A symbol from the music font; `at` is its origin on the baseline.
struct Glyph {
    char32_t symbol = 0;
    Point at;
    Id event = 0; // 0 for clefs and the like
    double scale = 1;
    Tone tone = 0;
    double turn = 0; // around its origin, in degrees clockwise
};

struct Line {
    Point from;
    Point to;
    double width = 0.13;
    Tone tone = 0;
};

// A beam: a slanted bar with vertical ends.
struct Beam {
    Point from; // middle of the bar's left end
    Point to;
    double thickness = 0.5;
    Tone tone = 0;
};

// A tie or a slur.
struct Tie {
    Point from;
    Point to;
    bool curvesUp = false;
    double height = 0; // of the control points; 0 for the usual shape
    Tone tone = 0;
};

struct Label {
    std::string text;
    Point at;             // baseline
    enum Align { Left, Center, Right } align = Left;
    double size = 2;      // font size
    bool bold = false;
};

// A marking that can be moved on its own. One that goes on to the next line has a part on each.
struct PlacedMark {
    MarkRef ref;
    int system = 0;
    double x = 0;        // of the moment that it belongs to
    double y = 0;        // its baseline, or the middle of a crescendo
    double standard = 0; // where that is if it has not been moved
    double left = 0;     // what it covers
    double top = 0;
    double right = 0;
    double bottom = 0;
    bool continued = false; // from the line before
};

// Where a note or rest of one voice is on the page.
struct Slot {
    int staff = 0;
    int voice = 0;
    Moment at;
    int system = 0;
    double x = 0;     // left edge of the noteheads
    double end = 0;   // where the next slot begins
    double top = 0;   // top staff line
    double highest = 0; // of its notes, counted from the top line
    double lowest = 4;
};

struct System {
    int firstBar = 0;
    int lastBar = 0;
    double top = 0; // top line of the first staff
    double bottom = 0;
    double highest = 0; // including notes and stems outside the staves
    double lowest = 0;
    std::vector<double> staffTops;
    // Where markings stand, also those that are not there yet.
    struct Lines {
        double chords = 0;
        double dynamics = 0;
        std::array<double, maxVoices> lyrics = {}; // the first verse, by voice
        double ottavaAbove = 0;
        double ottavaBelow = 0;
        double texts = 0;
        double pedal = 0;
    };
    std::vector<Lines> lines = {}; // by staff
    double tempo = 0;              // and rehearsal marks and texts for everybody
};

constexpr double verseDistance = 2.5; // from one verse to the next

// Where a text stands, or would stand.
struct TextPlace {
    Point at;
    Label::Align align = Label::Left;
    double size = 2;
    bool bold = false;
};

struct Layout {
    std::vector<Glyph> glyphs;
    std::vector<Line> lines;
    std::vector<Beam> beams;
    std::vector<Tie> ties;
    std::vector<Label> labels;
    std::vector<Slot> slots;
    std::vector<System> systems;
    std::vector<PlacedMark> marks;
    std::vector<double> barStart; // x of each bar's left edge
    std::vector<double> musicStart; // x after a bar's key and time signature
    std::vector<double> barEnd;
    std::vector<double> barLength; // in whole notes
    double width = 0;
    double height = 0;
    // On paper, page n reaches from n * pageHeight down to (n + 1) * pageHeight.
    int pages = 1;
    double pageHeight = 0;
    bool fits = true; // false if a system is higher than a page
    TextPlace title; // also if there is none
    TextPlace composer;

    // The slot at or just before a moment. nullptr if there is none.
    const Slot* slotAt(int staff, Moment at, int voice = 0) const;
    // x of any moment, between slots too; for the playback marker.
    double xAt(Moment at) const;
    double xAt(int bar, double time) const; // time in whole notes
    int systemOf(int bar) const;

    // The staff nearest to a point, and what is there. nullopt far away from the music.
    struct Hit {
        int staff = 0;
        int voice = 0;
        Moment at;            // start of the note or rest
        int fromMiddle = 0;   // lines and spaces above the middle line
        double time = 0;      // time in the bar at this x, in whole notes
    };
    // Of one voice, or else of the voice whose note is nearest.
    std::optional<Hit> hitTest(Point p, std::optional<int> voice = {}) const;

    // Where a text of this kind stands or would stand: a lyric, a chord symbol, a text, a tempo or a fingering.
    TextPlace textPlace(const MarkRef& ref) const;
    const PlacedMark* placedMark(const MarkRef& ref) const;

    // The marking at a point, or nullptr.
    const PlacedMark* markAt(Point p) const;
    // Where a marking goes if it is dragged from one point to another. From left to right it jumps from
    // note to note, and up and down it moves in steps. Near its standard height it snaps to it.
    struct Landing {
        Moment to;
        int lift = 0;
    };
    Landing landing(const Score& score, const PlacedMark& mark, Point from, Point to) const;
};

// One endless page, for looking at music without page breaks. The app itself shows pages.
Layout layoutScore(const Score& score, double width);

// Pages of paper, without their margins.
struct PageFormat {
    double width = 0;
    double height = 0;
    bool joinRests = false; // draw several empty bars as one, as musicians expect in a part
    std::string part = {};  // the instrument's name, for the top of its part
};
Layout layoutPages(const Score& score, const PageFormat& format);

} // namespace toccata
