#pragma once
#include "model/score.h"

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
};

struct Layout {
    std::vector<Glyph> glyphs;
    std::vector<Line> lines;
    std::vector<Beam> beams;
    std::vector<Tie> ties;
    std::vector<Label> labels;
    std::vector<Slot> slots;
    std::vector<System> systems;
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
