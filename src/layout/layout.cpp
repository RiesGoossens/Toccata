#include "layout/layout.h"

#include "layout/textwidths.h"
#include "model/notation.h"
#include "model/repeats.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <tuple>
#include <functional>

namespace toccata {
namespace {

// SMuFL code points and the glyph sizes of Leland, in staff spaces.
constexpr char32_t brace = 0xE000, gClef = 0xE050, gClef8Below = 0xE052, cClef = 0xE05C, fClef = 0xE062;
constexpr char32_t timeDigit0 = 0xE080, dotSymbol = 0xE1E7, tempoQuarter = 0xECA5;
constexpr char32_t wholeHead = 0xE0A2, halfHead = 0xE0A3, blackHead = 0xE0A4;
constexpr char32_t flagUp8th = 0xE240, flagDown8th = 0xE241; // shorter flags follow in pairs
constexpr char32_t flatSign = 0xE260, naturalSign = 0xE261, sharpSign = 0xE262, doubleSharp = 0xE263,
                   doubleFlat = 0xE264;
constexpr char32_t wholeRest = 0xE4E3; // shorter rests follow in order
constexpr char32_t tupletDigit0 = 0xE880, fingerDigit0 = 0xED10, tremoloStroke1 = 0xE220;
constexpr char32_t wavyPiece = 0xEAA9, wavyArrow = 0xEAAD, breathComma = 0xE4CE, caesuraSign = 0xE4D1;
constexpr char32_t pedalDown = 0xE650, pedalUp = 0xE655;
// Above a note; the symbol for below follows it.
constexpr std::pair<Articulation, char32_t> articulationSymbols[] = {
    {Staccato, 0xE4A2}, {Tenuto, 0xE4A4}, {Accent, 0xE4A0}, {Marcato, 0xE4AC}, {Fermata, 0xE4C0}};
struct OrnamentSymbol {
    Articulation ornament;
    char32_t symbol;
    double width, above, below; // the baseline
};
// From the note outward.
constexpr OrnamentSymbol ornamentSymbols[] = {{Harmonic, 0xE614, 0.72, 0.72, 0}, {Stopped, 0xE5E5, 1.25, 1.25, 0},
    {SnapPizzicato, 0xE631, 1.08, 1.56, 0}, {DownBow, 0xE610, 1.26, 1.17, 0}, {UpBow, 0xE612, 1.05, 1.37, 0}, {Trill, 0xE566, 1.53, 1.53, 0}, {Turn, 0xE567, 1.82, 0.93, 0},
    {InvertedTurn, 0xE568, 1.82, 0.93, 0}, {ShortTrill, 0xE56C, 1.89, 0.99, 0}, {Mordent, 0xE56D, 1.89, 1.26, 0.31}};
constexpr char32_t segnoSign = 0xE047, codaSign = 0xE048;

struct OttavaSymbol {
    char32_t symbol;
    double width;
};
OttavaSymbol ottavaSymbol(const std::string& text)
{
    switch (octavesOf(text)) {
    case -1: return {0xE51C, 3.18};
    case 2: return {0xE515, 5.24};
    case -2: return {0xE51D, 5.02};
    default: return {0xE511, 3.38};
    }
}

// A small accidental over or under an ornament: how far it reaches up and down.
constexpr double smallAccidental = 0.6;
std::pair<double, double> smallAccidentalHeight(const std::optional<int>& alter)
{
    if (!alter)
        return {0, 0};
    return *alter < 0 ? std::pair(1.09, 0.62) : std::pair(0.8, 1.0); // with some air below
}

// "1+3" as its fingers, from the lowest up.
std::vector<char> fingersOf(const std::string& fingering)
{
    std::vector<char> out;
    for (size_t i = 0; i < fingering.size(); i += 2)
        out.push_back(fingering[i]);
    return out;
}
constexpr double fingerHeight = 1.25;

struct DynamicSymbol {
    char32_t symbol;
    double left, right; // what it covers, from its origin
};
std::optional<DynamicSymbol> dynamicSymbol(const std::string& text)
{
    static const std::map<std::string, DynamicSymbol> symbols = {{"ppp", {0xE52A, -0.38, 3.86}}, {"pp", {0xE52B, -0.38, 2.56}},
        {"p", {0xE520, -0.38, 1.27}}, {"mp", {0xE52C, 0, 2.78}}, {"mf", {0xE52D, 0, 2.83}}, {"f", {0xE522, -0.55, 1.34}},
        {"ff", {0xE52F, -0.55, 2.35}}, {"fff", {0xE530, -0.55, 3.35}}, {"sfz", {0xE539, 0, 2.79}}};
    const auto found = symbols.find(text);
    return found == symbols.end() ? std::nullopt : std::optional(found->second);
}

constexpr double staffHeight = 4;
constexpr double stemWidth = 0.1;
constexpr double staffLineWidth = 0.11;
constexpr double barlineWidth = 0.18;
constexpr double thickBarlineWidth = 0.55;
constexpr double thinLineWidth = 0.12;
constexpr double stemLength = 3.5;
constexpr double beamThickness = 0.5;
constexpr double beamStep = 0.75;
// Smallest distances. Notes far above or below a staff push things further apart.
constexpr double staffDistance = 6.5;
constexpr double systemDistance = 8;
constexpr double clearance = 2;
constexpr double pageMargin = 4;
constexpr double topMargin = 6;
constexpr double graceScale = 0.6;
constexpr double smallClefScale = 0.72;
constexpr double smallClefRoom = 2.5; // in front of a note or a barline
constexpr double repeatRoom = 1.6;    // for a repeat sign that is not the barline itself
constexpr double lyricSize = 2;
constexpr double chordSize = 2.2;
constexpr double textSize = 2;
constexpr double tempoSize = 2.2;
constexpr double tempoNoteScale = 0.7;
constexpr double rehearsalSize = 2.6;
constexpr double endingSize = 1.9;
// The standard heights of markings, counted from the nearest staff line to their baseline. They are the
// same in the whole score. Only where notes are in the way, all of a kind on that line of music move out.
constexpr double dynamicsHeight = 3.5;
constexpr double lyricsHeight = 3.4;
constexpr double chordsHeight = 2.6;
constexpr double tempoHeight = 2.3;
constexpr double lyricsUnderDynamics = 2.6; // from line to line
constexpr double lyricsUnderLyrics = verseDistance;
constexpr double tempoOverChords = 2.5;
constexpr double ottavaHeight = 2.6; // also of texts
constexpr double ottavaBelowHeight = 3.2;
constexpr double pedalHeight = 3.9;
constexpr double pedalUnderOthers = 2.8;
constexpr double pedalScale = 0.8;
constexpr double liftStep = 0.5;
// Dragged this close to its standard height, a marking goes back to it.
constexpr double snapDistance = 0.9;

double textWidth(const std::string& text, double size, bool bold = false)
{
    int width = 0;
    for (size_t i = 0; i < text.size();) {
        const auto byte = static_cast<unsigned char>(text[i]);
        const int more = byte >= 0xF0 ? 3 : byte >= 0xE0 ? 2 : byte >= 0xC0 ? 1 : 0;
        char32_t letter = more == 0 ? byte : byte & (0x3Fu >> more);
        for (++i; i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80; ++i)
            letter = letter << 6 | (static_cast<unsigned char>(text[i]) & 0x3Fu);
        const auto known = std::ranges::lower_bound(letterWidths, letter, {}, &LetterWidth::letter);
        // The system draws what the font does not have, such as Chinese, and those letters can be wide.
        width += known == std::end(letterWidths) || known->letter != letter ? 1000 : bold ? known->bold : known->roman;
    }
    return width * size / 1000;
}

// With real flat and sharp signs.
std::string chordText(const std::string& chord)
{
    std::string out;
    for (size_t i = 0; i < chord.size(); ++i) {
        const bool afterName = i > 0 && ((chord[i - 1] >= 'A' && chord[i - 1] <= 'G') || chord[i - 1] == 'b' || chord[i - 1] == '#');
        const bool beforeNumber = i + 1 < chord.size() && chord[i + 1] >= '0' && chord[i + 1] <= '9';
        if (chord[i] == '#')
            out += "\u266F";
        else if (chord[i] == 'b' && (afterName || beforeNumber))
            out += "\u266D";
        else
            out += chord[i];
    }
    return out;
}

double headWidth(NoteValue value) { return value == NoteValue::Whole ? 1.492 : 1.3; }

double accidentalWidth(int alter)
{
    switch (alter) {
    case -2: return 1.5;
    case -1: return 0.85;
    case 0: return 0.69;
    case 1: return 1.0;
    default: return 1.1;
    }
}

char32_t accidentalSymbol(int alter)
{
    switch (alter) {
    case -2: return doubleFlat;
    case -1: return flatSign;
    case 0: return naturalSign;
    case 1: return sharpSign;
    default: return doubleSharp;
    }
}

// The clef's symbol, and the line it sits on, counted down from the top line.
std::pair<char32_t, int> clefSymbol(Clef clef)
{
    switch (clef) {
    case Clef::Treble: return {gClef, 3};
    case Clef::Treble8Below: return {gClef8Below, 3};
    case Clef::Alto: return {cClef, 2};
    case Clef::Tenor: return {cClef, 1};
    case Clef::Bass: return {fClef, 1};
    }
    return {gClef, 3};
}

double keyWidth(int fifths)
{
    return fifths == 0 ? 0 : std::abs(fifths) * accidentalWidth(fifths > 0 ? 1 : -1) + 0.6;
}

double digitWidth(int digit)
{
    static constexpr double widths[] = {1.616, 1.404, 1.568, 1.516, 1.828, 1.508, 1.608, 1.524, 1.632, 1.608};
    return widths[digit];
}

double numberWidth(int n)
{
    double width = 0;
    for (; n > 0; n /= 10)
        width += digitWidth(n % 10);
    return width;
}

double timeWidth(const BarInfo& info) { return std::max(numberWidth(info.beats), numberWidth(info.beatUnit)) + 0.8; }

int flagCount(NoteValue value) { return std::max(0, int(value) - int(NoteValue::Quarter)); }

// Horizontal room for a length of time: longer notes get more, but not in proportion.
double naturalSpace(Fraction length)
{
    return std::max(1.8, 3.6 + 1.3 * std::log2(length.toDouble() * 4));
}

// A grace note or chord, which stands to the left of its note.
struct GraceItem {
    std::vector<Pitch> pitches = {}; // as written, from low to high
    std::vector<std::optional<int>> accidentals = {};
    double place = 0; // how far its heads are left of the column
};

// An event with what the engraver needs to know about it.
struct Item {
    const Event* event = nullptr;
    Fraction start;
    int voice = 0;
    int middle = 0; // the staff position of the middle line, which depends on the clef
    std::vector<Pitch> pitches = {}; // as written
    std::vector<std::optional<int>> accidentals = {}; // one per note; empty if none is printed
    std::vector<double> accidentalPlaces = {};        // how far they are left of the column
    std::vector<bool> displaced = {}; // heads on the other side of the stem
    bool stemUp = true;
    bool hidden = false;  // a rest that another voice has too
    double shift = 0;     // to the right, out of the way of another voice
    double x = 0;
    int beamGroup = -1;
    int octaves = 0;      // that an 8va line takes off the page
    double arpeggioPlace = 0; // how far an arpeggio is left of the column
    double tip = 0;       // end of the stem, or of the notes without one
    std::vector<GraceItem> graces = {};
};

struct VoicePlan {
    int voice = 0;
    std::vector<Item> items;
};

// One bar of one staff, ready to place.
struct BarPlan {
    std::vector<VoicePlan> voices; // only those with events
    struct SmallClef {
        Fraction at;
        Clef clef;
        double place; // how far it is left of the column
    };
    std::vector<SmallClef> clefs = {}; // those after the start of the bar
    bool slurAbove = false;        // needs room for a slur
    bool slurBelow = false;

    bool shared() const { return voices.size() > 1 || (voices.size() == 1 && voices[0].voice > 0); }
    const std::vector<Item>* items(int voice) const
    {
        for (const VoicePlan& v : voices) {
            if (v.voice == voice)
                return &v.items;
        }
        return nullptr;
    }
};

// All staves of one bar share one set of columns.
struct Column {
    Fraction start;
    double before = 0; // room for accidentals
    double after = 0;  // room for notes that stand aside
    double space = 0;
    double x = 0;
};

// A crescendo, an 8va line or a pedal.
struct Span {
    int staff;
    Moment start;
    Moment end;
    Mark mark;

    bool isOttava(bool above) const { return mark.kind == Mark::Ottava && (octavesOf(mark.text) > 0) == above; }
};

class Engraver {
public:
    Engraver(const Score& score, double width, const PageFormat* format = nullptr)
        : m_score(score), m_format(format), m_margin(format ? 0 : pageMargin), m_joined(size_t(score.barCount()), 1)
    {
        m_out.width = width;
        m_out.barStart.resize(score.barCount());
        m_out.barEnd.resize(score.barCount());
        m_out.musicStart.resize(score.barCount());
        for (const BarInfo& info : score.barInfo)
            m_out.barLength.push_back(info.length().toDouble());
        m_barClefs.resize(size_t(score.staffCount()));
        m_braces = format && std::ranges::any_of(score.staves, [](const StaffPtr& s) { return s->instrument.twoStaves; });
        m_kinds.resize(size_t(score.staffCount()));
        for (int staff = 0; staff < score.staffCount(); ++staff) {
            for (int bar = 0; bar < score.barCount(); ++bar) {
                const std::vector<Voice>& voices = score.bar(staff, bar).voices;
                for (size_t voice = 0; voice < voices.size(); ++voice) {
                    for (const Event& e : voices[voice].events)
                        m_kinds[size_t(staff)].verses[voice] = std::max(m_kinds[size_t(staff)].verses[voice], e.verseCount());
                }
                for (const Mark& mark : score.bar(staff, bar).marks) {
                    m_kinds[size_t(staff)].chords |= mark.kind == Mark::Chord;
                    m_kinds[size_t(staff)].dynamics |= mark.kind == Mark::Dynamic || mark.isHairpin();
                    if (mark.hasLength()) {
                        const Moment start{bar, mark.at};
                        m_spans.push_back({staff, start, advance(score, start, mark.length), mark});
                    }
                }
            }
        }
    }

    Layout run()
    {
        for (int bar = 0; bar < m_score.barCount(); ++bar)
            planBar(bar);
        findSlurs();
        if (m_format && m_format->joinRests)
            joinRests();
        breakIntoSystems();
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            for (int voice = 0; voice < maxVoices; ++voice) {
                const std::vector<Placed> music = musicOf(staff, voice);
                placeTies(staff, music);
                placeSlurs(staff, music);
                placeGlissandos(staff, music);
                for (int verse = 0; verse < m_kinds[size_t(staff)].verses[size_t(voice)]; ++verse)
                    placeLyrics(staff, music, verse);
            }
        }
        std::ranges::sort(m_out.slots, [](const Slot& a, const Slot& b) {
            return std::tuple(a.staff, a.voice, a.at) < std::tuple(b.staff, b.voice, b.at);
        });
        return std::move(m_out);
    }

private:
    static double yOf(const Item& item, const Pitch& written) { return (item.middle - written.diatonic()) * 0.5 + 2; }
    static double highestY(int, const Item& item) { return yOf(item, item.pitches.back()); }
    static double lowestY(int, const Item& item) { return yOf(item, item.pitches.front()); }

    void planBar(int bar)
    {
        std::map<Fraction, Column> columns;
        columns[0].start = 0;
        std::vector<BarPlan> plans;
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            const Bar& music = m_score.bar(staff, bar);
            BarPlan plan;
            const auto middleAt = [&](Fraction t) {
                Clef clef = m_score.staves[staff]->instrument.clef;
                if (bar > 0)
                    clef = m_lastClefs[size_t(staff)];
                for (const ClefChange& change : music.clefs) {
                    if (change.at <= t)
                        clef = change.clef;
                }
                return m_score.middleLineWith(staff, clef);
            };
            for (int voice = 0; voice < int(music.voices.size()); ++voice) {
                VoicePlan v{voice, {}};
                Fraction t;
                for (const Event& event : music.voices[size_t(voice)].events) {
                    Item item;
                    item.event = &event;
                    item.start = t;
                    item.voice = voice;
                    item.octaves = octavesAt(staff, {bar, t});
                    item.middle = (music.clefs.empty() && t > Fraction(0) ? v.items.back().middle - 7 * v.items.back().octaves : middleAt(t)) + 7 * item.octaves;
                    item.pitches = writtenPitches(staff, bar, event.notes);
                    for (const Grace& grace : event.graces)
                        item.graces.push_back({writtenPitches(staff, bar, grace.notes)});
                    v.items.push_back(std::move(item));
                    t += event.length();
                }
                if (!v.items.empty())
                    plan.voices.push_back(std::move(v));
            }
            for (VoicePlan& v : plan.voices) {
                for (Item& item : v.items)
                    item.stemUp = plan.shared() ? v.voice % 2 == 0 : stemGoesUp(staff, {&item});
                groupBeams(staff, bar, v.items, plan.shared());
            }
            planColumns(staff, bar, plan, columns);
            if (bar == 0)
                m_lastClefs.push_back(m_score.staves[staff]->instrument.clef);
            m_barClefs[size_t(staff)].push_back(!music.clefs.empty() && music.clefs[0].at == Fraction(0) ? music.clefs[0].clef : m_lastClefs[size_t(staff)]);
            if (!music.clefs.empty())
                m_lastClefs[size_t(staff)] = music.clefs.back().clef;
            for (const Mark& mark : music.marks) {
                if (mark.kind == Mark::Chord)
                    columns[mark.at].start = mark.at;
            }
            plans.push_back(std::move(plan));
        }
        std::vector<Column> list;
        for (auto& [start, column] : columns)
            list.push_back(column);
        const Fraction length = m_score.barInfo[bar].length();
        for (size_t i = 0; i < list.size(); ++i)
            list[i].space = naturalSpace((i + 1 < list.size() ? list[i + 1].start : length) - list[i].start);
        makeRoomForText(bar, plans, list);
        m_columns.push_back(std::move(list));
        m_plans.push_back(std::move(plans));
    }

    int octavesAt(int staff, Moment at) const
    {
        int out = 0;
        for (const Span& s : m_spans) {
            if (s.mark.kind == Mark::Ottava && s.staff == staff && s.start <= at && at < s.end)
                out = octavesOf(s.mark.text); // as Score::octavesAt(), the last one that started
        }
        return out;
    }

    std::vector<Pitch> writtenPitches(int staff, int bar, const std::vector<Note>& notes) const
    {
        std::vector<Pitch> out;
        for (const Note& note : notes)
            out.push_back(m_score.written(staff, bar, note.pitch()));
        std::ranges::sort(out, {}, [](const Pitch& p) { return std::pair(p.diatonic(), p.alter); });
        return out;
    }

    // What the voices of one staff do to each other: accidentals in force, heads and rests in the way.
    void planColumns(int staff, int bar, BarPlan& plan, std::map<Fraction, Column>& columns)
    {
        std::map<Fraction, std::vector<Item*>> together;
        for (VoicePlan& v : plan.voices) {
            for (Item& item : v.items)
                together[item.start].push_back(&item);
        }
        std::map<int, int> inForce;
        std::map<int, const Item*> previous; // by voice
        const int fifths = m_score.writtenFifths(staff, bar);
        for (auto& [start, items] : together) {
            double left = 0;
            double shift = 0;
            for (size_t i = 0; i < items.size(); ++i) {
                Item& item = *items[i];
                if (item.event->isRest()) {
                    item.hidden = std::any_of(items.begin(), items.begin() + int(i), [&](const Item* other) {
                        return other->event->isRest() && other->event->length() == item.event->length();
                    });
                    continue;
                }
                displaceHeads(item);
                for (int tries = 0; tries < 3; ++tries) {
                    const bool blocked = std::any_of(items.begin(), items.begin() + int(i), [&](const Item* other) {
                        return !other->event->isRest() && other->shift == item.shift && inTheWay(*other, item);
                    });
                    if (blocked)
                        item.shift += 1.42 + (std::ranges::any_of(items[0]->displaced, std::identity{}) ? 1 : 0);
                }
                shift = std::max(shift, item.shift);
                if (!item.stemUp && std::ranges::any_of(item.displaced, std::identity{}))
                    left = std::max(left, headWidth(item.event->duration.value) - stemWidth - item.shift);
            }
            for (Item* item : items) {
                for (GraceItem& grace : item->graces) {
                    for (const Pitch& p : grace.pitches) {
                        const auto known = inForce.find(p.diatonic() - 7 * item->octaves);
                        const bool print = p.alter != (known != inForce.end() ? known->second : keyAlter(fifths, p.step));
                        grace.accidentals.push_back(print ? std::optional(p.alter) : std::nullopt);
                        if (print)
                            inForce[p.diatonic() - 7 * item->octaves] = p.alter;
                    }
                }
            }
            struct Sign {
                double y;
                int alter;
                Item* item;
                size_t note;
            };
            std::vector<Sign> signs;
            std::map<int, int> now = inForce;
            for (Item* item : items) {
                for (size_t n = 0; n < item->pitches.size(); ++n) {
                    const Pitch& p = item->pitches[n];
                    const auto known = inForce.find(p.diatonic() - 7 * item->octaves); // as it looks on the page
                    const int expected = known != inForce.end() ? known->second : keyAlter(fifths, p.step);
                    const Item* before = previous[item->voice];
                    const bool tied = before ? tiedInto(*before, p) : continuesTie(staff, bar, item->voice, p);
                    const bool twice = std::ranges::any_of(signs, [&](const Sign& s) {
                        return s.y == yOf(*item, p) && s.alter == p.alter;
                    });
                    const bool print = p.alter != expected && !tied && !twice;
                    item->accidentals.push_back(print ? std::optional(p.alter) : std::nullopt);
                    item->accidentalPlaces.push_back(0);
                    if (print)
                        signs.push_back({yOf(*item, p), p.alter, item, n});
                    if (print || known != inForce.end())
                        now[p.diatonic() - 7 * item->octaves] = p.alter;
                }
            }
            inForce = std::move(now);
            for (const Item* item : items)
                previous[item->voice] = item;
            // From top to bottom, each sign goes as near to the notes as the ones above it allow.
            std::ranges::sort(signs, {}, &Sign::y);
            std::vector<double> laneBottom;
            std::vector<double> laneWidth;
            std::vector<size_t> laneOf;
            for (const Sign& sign : signs) {
                size_t lane = 0;
                while (lane < laneBottom.size() && sign.y - laneBottom[lane] < 2.9)
                    ++lane;
                if (lane == laneBottom.size()) {
                    laneBottom.push_back(0);
                    laneWidth.push_back(0);
                }
                laneBottom[lane] = sign.y;
                laneWidth[lane] = std::max(laneWidth[lane], accidentalWidth(sign.alter));
                laneOf.push_back(lane);
            }
            double width = left;
            std::vector<double> laneEnd;
            for (double w : laneWidth)
                laneEnd.push_back(width += w + 0.2);
            for (size_t i = 0; i < signs.size(); ++i)
                signs[i].item->accidentalPlaces[signs[i].note] = laneEnd[laneOf[i]];
            for (Item* item : items) {
                if (item->event->articulations & arpeggios)
                    item->arpeggioPlace = width += 1.1;
            }
            for (Item* item : items) {
                for (size_t i = item->graces.size(); i-- > 0;) {
                    GraceItem& grace = item->graces[i];
                    grace.place = width += 0.4 + headWidth(NoteValue::Quarter) * graceScale;
                    double signs = 0;
                    for (const std::optional<int>& alter : grace.accidentals)
                        signs = std::max(signs, alter ? accidentalWidth(*alter) * graceScale + 0.15 : 0);
                    width += signs;
                }
                width += item->graces.empty() ? 0 : 0.3;
            }
            for (const ClefChange& change : m_score.bar(staff, bar).clefs) {
                if (change.at == start && start > Fraction(0))
                    plan.clefs.push_back({start, change.clef, width += smallClefRoom});
            }
            Column& column = columns[start];
            column.start = start;
            column.before = std::max(column.before, width);
            column.after = std::max(column.after, shift);
        }
        // A clef can also change while a long note or a rest goes on.
        for (const ClefChange& change : m_score.bar(staff, bar).clefs) {
            if (change.at == Fraction(0) || together.contains(change.at))
                continue;
            plan.clefs.push_back({change.at, change.clef, smallClefRoom});
            Column& column = columns[change.at];
            column.start = change.at;
            column.before = std::max(column.before, smallClefRoom);
        }
    }

    // Neighbouring notes cannot share one side of the stem.
    static void displaceHeads(Item& item)
    {
        const size_t count = item.pitches.size();
        item.displaced.assign(count, false);
        const auto collides = [&](size_t a, size_t b) {
            return std::abs(item.pitches[a].diatonic() - item.pitches[b].diatonic()) <= 1;
        };
        if (item.stemUp) {
            for (size_t i = 1; i < count; ++i)
                item.displaced[i] = collides(i, i - 1) && !item.displaced[i - 1];
        } else {
            for (size_t i = count - 1; i-- > 0;)
                item.displaced[i] = collides(i, i + 1) && !item.displaced[i + 1];
        }
    }

    // Whether two voices cannot stand at the same x.
    static bool inTheWay(const Item& a, const Item& b)
    {
        if (a.stemUp == b.stemUp)
            return true;
        const Item& up = a.stemUp ? a : b;
        const Item& down = a.stemUp ? b : a;
        const int gap = up.pitches.front().diatonic() - down.pitches.back().diatonic();
        const auto head = [](const Item& i) { return std::min(int(i.event->duration.value), int(NoteValue::Quarter)); };
        const bool share = gap == 0 && head(a) == head(b) && a.event->duration.dots == b.event->duration.dots
            && up.pitches.front().alter == down.pitches.back().alter;
        return gap < 2 && !share;
    }

    // Words can need more room than the notes that they belong to.
    void makeRoomForText(int bar, const std::vector<BarPlan>& plans, std::vector<Column>& columns) const
    {
        const auto indexOf = [&](Fraction at) {
            return size_t(std::ranges::find(columns, at, &Column::start) - columns.begin());
        };
        const auto require = [&](size_t from, size_t to, double width) {
            double room = 0;
            for (size_t i = from; i < to; ++i)
                room += columns[i].space + (i > from ? columns[i].before : 0);
            for (size_t i = from; i < to && room < width; ++i)
                columns[i].space += (width - room) / double(to - from);
        };
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            const Mark* last = nullptr;
            const auto chordWidth = [&] { return textWidth(writtenChord(staff, bar, last->text), chordSize) + 0.8; };
            for (const Mark& mark : m_score.bar(staff, bar).marks) {
                if (mark.kind != Mark::Chord)
                    continue;
                if (last)
                    require(indexOf(last->at), indexOf(mark.at), chordWidth());
                last = &mark;
            }
            if (last)
                require(indexOf(last->at), columns.size(), chordWidth());
            last = nullptr;
            // The last text in a bar can go on over the next one, unless there is another text.
            const auto wide = [&] { return std::min(40.0, textWidth(last->text, textSize) + 1); };
            for (const Mark& mark : m_score.bar(staff, bar).marks) {
                if (mark.kind != Mark::Text)
                    continue;
                if (last)
                    require(indexOf(last->at), indexOf(mark.at), wide());
                last = &mark;
            }
            if (last && bar + 1 < m_score.barCount() && std::ranges::any_of(m_score.bar(staff, bar + 1).marks, [](const Mark& m) { return m.kind == Mark::Text; }))
                require(indexOf(last->at), columns.size(), wide());
            for (const VoicePlan& v : plans[size_t(staff)].voices) {
                for (size_t i = 0; i < v.items.size(); ++i) {
                    const Item& item = v.items[i];
                    const unsigned signs = item.event->articulations;
                    if (signs & (Glissando | breaths))
                        require(indexOf(item.start), i + 1 < v.items.size() ? indexOf(v.items[i + 1].start) : columns.size(), signs & Glissando ? 4.5 : 3.4);
                }
            }
            for (const VoicePlan& v : plans[size_t(staff)].voices) {
                const Item* before = nullptr;
                for (const Item& item : v.items) {
                    const double half = lyricWidth(*item.event) / 2;
                    if (half <= 0)
                        continue;
                    if (before) {
                        require(indexOf(before->start), indexOf(item.start),
                                lyricWidth(*before->event) / 2 + half + 0.9);
                    } else if (half > 1.2) {
                        Column& column = columns[indexOf(item.start)];
                        column.before = std::max(column.before, half - 1.2);
                    }
                    before = &item;
                }
                if (before)
                    require(indexOf(before->start), columns.size(), lyricWidth(*before->event) / 2 + 1);
            }
        }
    }

    // Of the widest verse; 0 without words.
    static double lyricWidth(const Event& event)
    {
        double width = 0;
        for (int verse = 0; verse < event.verseCount(); ++verse) {
            if (const std::string text = event.lyricOf(verse); text != "_")
                width = std::max(width, textWidth(text, lyricSize));
        }
        return width;
    }

    std::string writtenChord(int staff, int bar, const std::string& chord) const
    {
        return chordText(toccata::writtenChord(m_score, staff, bar, chord));
    }

    static bool tiedInto(const Item& before, const Pitch& written)
    {
        for (size_t i = 0; i < before.pitches.size(); ++i) {
            if (before.event->notes[i].tiedToNext && before.pitches[i] == written)
                return true;
        }
        return false;
    }

    bool continuesTie(int staff, int bar, int voice, const Pitch& written) const
    {
        if (bar == 0 || voice >= int(m_score.bar(staff, bar - 1).voices.size()))
            return false;
        const std::vector<Event>& before = m_score.bar(staff, bar - 1).voices[size_t(voice)].events;
        return !before.empty() && std::ranges::any_of(before.back().notes, [&](const Note& n) {
            return n.tiedToNext && m_score.written(staff, bar, n.pitch()) == written;
        });
    }

    // The note farthest from the middle line decides; on a draw the stem goes down.
    bool stemGoesUp(int staff, const std::vector<const Item*>& items) const
    {
        double highest = 1e9;
        double lowest = -1e9;
        for (const Item* item : items) {
            if (item->event->isRest())
                continue;
            highest = std::min(highest, highestY(staff, *item));
            lowest = std::max(lowest, lowestY(staff, *item));
        }
        return lowest - 2 > 2 - highest;
    }

    // On the side of the heads if all stems go the same way, and above if not.
    static bool slurIsAbove(const Item& first, bool shared, bool allStemsUp) { return shared ? first.stemUp : !allStemsUp; }

    // The bars that need room for a slur.
    void findSlurs()
    {
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            for (int voice = 0; voice < maxVoices; ++voice) {
                const Item* first = nullptr;
                int firstBar = 0;
                bool allUp = true;
                for (int bar = 0; bar < m_score.barCount(); ++bar) {
                    const std::vector<Item>* items = m_plans[bar][staff].items(voice);
                    for (size_t i = 0; items && i < items->size(); ++i) {
                        const Item& item = (*items)[i];
                        const bool up = item.event->isRest() || item.stemUp;
                        allUp = allUp && up;
                        if (item.event->slurEnd && first) {
                            const bool above = slurIsAbove(*first, m_plans[firstBar][staff].shared(), allUp);
                            for (int b = firstBar; b <= bar; ++b)
                                (above ? m_plans[b][staff].slurAbove : m_plans[b][staff].slurBelow) = true;
                            first = nullptr;
                        }
                        if (item.event->slurStart) {
                            first = &item;
                            firstBar = bar;
                            allUp = up;
                        }
                    }
                }
            }
        }
    }

    // Beams join flagged notes within one beat. In 6/8 that is a dotted quarter.
    void groupBeams(int staff, int bar, std::vector<Item>& items, bool fixedStems)
    {
        const std::vector<Fraction> beats = m_score.barInfo[bar].beatStarts();
        int number = 0;
        for (size_t i = 0; i < items.size();) {
            size_t end = i;
            const auto beatOf = [&](const Item& item) {
                return std::ranges::upper_bound(beats, item.start) - beats.begin();
            };
            const auto beamable = [](const Item& item) {
                return !item.event->isRest() && flagCount(item.event->duration.value) > 0;
            };
            while (end < items.size() && beamable(items[end])
                   && beatOf(items[end]) == beatOf(items[i]))
                ++end;
            if (end - i >= 2) {
                std::vector<const Item*> group;
                for (size_t k = i; k < end; ++k)
                    group.push_back(&items[k]);
                const bool up = fixedStems ? items[i].stemUp : stemGoesUp(staff, group);
                for (size_t k = i; k < end; ++k) {
                    items[k].beamGroup = number;
                    items[k].stemUp = up;
                }
                ++number;
            }
            i = std::max(end, i + 1);
        }
    }

    bool keyChanges(int bar) const { return bar > 0 && m_score.barInfo[bar].fifths != m_score.barInfo[bar - 1].fifths; }
    bool timeChanges(int bar) const { return bar > 0 && !m_score.barInfo[bar].sameTime(m_score.barInfo[bar - 1]); }

    // A new key can take away sharps or flats without adding any.
    double keyRoom(int staff, int bar, bool startsSystem) const
    {
        const int fifths = m_score.writtenFifths(staff, bar);
        double width = startsSystem || keyChanges(bar) ? keyWidth(fifths) : 0;
        if (keyChanges(bar) && fifths == 0)
            width += std::abs(m_score.writtenFifths(staff, bar - 1)) * accidentalWidth(0) + 0.6;
        return width;
    }

    // Room for the signatures at the start of a bar. The first bar of a system always shows the key.
    double signatureWidth(int bar, bool startsSystem) const
    {
        double width = 0;
        for (int staff = 0; staff < m_score.staffCount(); ++staff)
            width = std::max(width, keyRoom(staff, bar, startsSystem));
        if (bar == 0 || timeChanges(bar))
            width += timeWidth(m_score.barInfo[bar]);
        if (width > 0 && !startsSystem)
            width += 0.8;
        return m_score.barInfo[bar].repeatStart ? width + repeatRoom : width;
    }

    // Whether any staff gets another clef at the start of a bar. It stands before the barline.
    bool clefChanges(int bar) const
    {
        for (int staff = 0; bar > 0 && bar < m_score.barCount() && staff < m_score.staffCount(); ++staff) {
            const std::vector<ClefChange>& clefs = m_score.bar(staff, bar).clefs;
            if (!clefs.empty() && clefs[0].at == Fraction(0))
                return true;
        }
        return false;
    }

    // Room at the end of a bar for what stands before the barline.
    double endRoom(int bar) const
    {
        return (clefChanges(bar + 1) ? smallClefRoom : 0) + (m_score.barInfo[bar].repeatEnd ? repeatRoom : 0);
    }
    double musicEnd(int bar) const { return m_out.barEnd[bar] - endRoom(bar); }

    void placeSignatures(int bar, bool startsSystem, double x, const std::vector<double>& tops)
    {
        const BarInfo& info = m_score.barInfo[bar];
        if (!startsSystem)
            x += 0.8;
        // Heights above the middle line in the treble clef, in the order that they are written.
        static constexpr int sharps[] = {4, 1, 5, 2, -1, 3, 0};
        static constexpr int flats[] = {0, 3, -1, 2, -2, 1, -3};
        double after = x;
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            double at = x;
            const auto accidentals = [&](int fifths, int alter) {
                // The tenor clef has its own pattern of sharps, so that they stay on the staff.
                static constexpr int tenorSharps[] = {-2, 2, -1, 3, 0, 4, 1};
                const Clef clef = m_barClefs[size_t(staff)][size_t(bar)];
                const bool tenor = clef == Clef::Tenor;
                const int lower = clef == Clef::Alto ? 1 : clef == Clef::Bass ? 2 : tenor && fifths < 0 ? -1 : 0;
                for (int i = 0; i < std::abs(fifths); ++i) {
                    const int height = (fifths < 0 ? flats : tenor ? tenorSharps : sharps)[i] - lower;
                    glyph(accidentalSymbol(alter), {at, tops[staff] + 2 - height * 0.5});
                    at += accidentalWidth(alter);
                }
            };
            const int fifths = m_score.writtenFifths(staff, bar);
            if (keyChanges(bar) && fifths == 0)
                accidentals(m_score.writtenFifths(staff, bar - 1), 0);
            if (startsSystem || keyChanges(bar))
                accidentals(fifths, fifths > 0 ? 1 : -1);
            after = std::max(after, x + keyRoom(staff, bar, startsSystem));
        }
        x = after;
        if (bar > 0 && !timeChanges(bar))
            return;
        const double width = timeWidth(info) - 0.8;
        const auto number = [&](int n, double y) {
            double right = x + (width + numberWidth(n)) / 2;
            for (; n > 0; n /= 10) {
                right -= digitWidth(n % 10);
                for (double top : tops)
                    glyph(timeDigit0 + char32_t(n % 10), {right, top + y});
            }
        };
        number(info.beats, 1);
        number(info.beatUnit, 3);
    }

    // Several empty bars become one with a number. What changes the key, time or tempo and the like starts a new one.
    void joinRests()
    {
        const auto isEmpty = [&](int bar) {
            if (m_score.barInfo[bar].shorter > Fraction(0))
                return false;
            for (int staff = 0; staff < m_score.staffCount(); ++staff) {
                const Bar& music = m_score.bar(staff, bar);
                const bool rests = std::ranges::all_of(music.voices, [](const Voice& v) {
                    return std::ranges::all_of(v.events, [](const Event& e) { return e.isRest(); });
                });
                if (!rests || !music.marks.empty() || (!music.clefs.empty() && music.clefs.back().at > Fraction(0)) || m_plans[bar][staff].slurAbove || m_plans[bar][staff].slurBelow)
                    return false;
            }
            return std::ranges::none_of(m_spans, [&](const Span& h) {
                return h.start < Moment{bar + 1, 0} && h.end > Moment{bar, 0};
            });
        };
        const auto startsAnew = [&](int bar) {
            const BarInfo& info = m_score.barInfo[bar];
            const BarInfo& before = m_score.barInfo[bar - 1];
            return keyChanges(bar) || timeChanges(bar) || clefChanges(bar) || info.tempo > 0 || info.rehearsal || !info.text.empty() || info.repeatStart
                || info.endings != before.endings || info.signs & unsigned(Segno | Coda) || before.repeatEnd
                || before.signs & unsigned(ToCoda | Fine) || before.jump != Jump::None;
        };
        for (int first = 0; first < m_score.barCount();) {
            int end = first;
            while (end < m_score.barCount() && isEmpty(end) && (end == first || !startsAnew(end)))
                ++end;
            if (end - first >= 2) {
                std::fill(m_joined.begin() + first, m_joined.begin() + end, 0);
                m_joined[size_t(first)] = end - first;
            }
            first = std::max(end, first + 1);
        }
    }

    double naturalWidth(int bar) const
    {
        if (m_joined[size_t(bar)] != 1)
            return m_joined[size_t(bar)] ? 14 + endRoom(bar + m_joined[size_t(bar)] - 1) : 0;
        double width = 1.2 + endRoom(bar);
        for (const Column& c : m_columns[bar])
            width += c.before + c.space + c.after;
        // What is for everybody stands next to each other, not through each other.
        if (bar + 1 < m_score.barCount() && !m_score.barInfo[bar].text.empty() && tempoWidth(bar + 1) > 0)
            width = std::max(width, std::min(60.0, tempoWidth(bar) + 1.5));
        return std::max(width, m_score.barInfo[bar].shorter > Fraction(0) ? 4.5 : 7.0);
    }

    // A part has its name at the top of the page instead.
    bool hasLabels() const { return !m_format || m_format->part.empty(); }

    double labelWidth() const
    {
        if (!hasLabels())
            return m_braces ? 1.5 : 0;
        double longest = 0;
        for (const StaffPtr& staff : m_score.staves)
            longest = std::max(longest, textWidth(staff->instrument.name, textSize));
        const bool braces = std::ranges::any_of(m_score.staves, [](const StaffPtr& s) { return s->instrument.twoStaves; });
        return longest + (braces ? 2.4 : 1.2);
    }

    // One line of music, not yet placed.
    struct Break {
        int first;
        int last; // the first bar of the next line
        double left;
        double musicStart;
        double stretch;
    };

    std::vector<Break> breakLines() const
    {
        std::vector<Break> out;
        const double right = m_out.width - m_margin;
        for (int first = 0; first < m_score.barCount();) {
            const double left = m_margin + (first == 0 ? labelWidth() : m_braces ? 1.5 : 0);
            const double musicStart = left + 4 + signatureWidth(first, true);
            const double room = std::max(10.0, right - musicStart);
            double natural = 0;
            int last = first;
            double signatures = 0;
            while (last < m_score.barCount()) {
                const double extra = last == first ? 0 : signatureWidth(last, false);
                if (last > first && signatures + extra + natural + naturalWidth(last) > room)
                    break;
                signatures += extra;
                natural += naturalWidth(last);
                last += std::max(1, m_joined[size_t(last)]);
            }
            // Fill the line, but leave a short last line short.
            double stretch = (room - signatures) / natural;
            if (last == m_score.barCount() || stretch < 1)
                stretch = std::min(stretch, 1.35);
            out.push_back({first, last, left, musicStart, stretch});
            first = last;
        }
        return out;
    }

    void breakIntoSystems()
    {
        double top = m_format ? 0 : topMargin;
        if (m_format) {
            m_out.title = {{m_out.width / 2, 4}, Label::Center, 4.5};
            m_out.composer = {{m_out.width, 7}, Label::Right, 2.2};
            if (!m_score.title.empty())
                m_out.labels.push_back({m_score.title, {m_out.width / 2, 4}, Label::Center, 4.5});
            if (!m_format->part.empty())
                m_out.labels.push_back({m_format->part, {0, 7}, Label::Left, 2.2});
            if (!m_score.composer.empty())
                m_out.labels.push_back({m_score.composer, {m_out.width, 7}, Label::Right, 2.2});
            top = !m_format->part.empty() || !m_score.composer.empty() ? 10 : !m_score.title.empty() ? 7 : 0;
            placeOnPages(top);
            return;
        }
        m_out.title = {{m_out.width / 2, top - 0.5}, Label::Center, 4};
        m_out.composer = {{m_out.width - pageMargin, top + 2}, Label::Right, 2.1};
        if (!m_score.title.empty())
            m_out.labels.push_back({m_score.title, {m_out.width / 2, top - 0.5}, Label::Center, 4});
        if (!m_score.composer.empty())
            m_out.labels.push_back({m_score.composer, {m_out.width - pageMargin, top + 2}, Label::Right, 2.1});
        if (!m_score.title.empty() || !m_score.composer.empty())
            top += 6;
        for (const Break& line : breakLines()) {
            const Extent extent = measure(line.first, line.last);
            // `top` already leaves the usual margin above the staff.
            top += std::max(0.0, extent.above() + clearance - topMargin);
            placeSystem(line, extent, top);
            const System& placed = m_out.systems.back();
            top = std::max(placed.bottom + systemDistance, placed.lowest + clearance + 3);
        }
        m_out.height = m_out.systems.empty()
            ? 0
            : std::max(m_out.systems.back().bottom + topMargin, m_out.systems.back().lowest + clearance);
    }

    // Fills each page and spreads its systems, so that the last one ends at the bottom.
    void placeOnPages(double firstTop)
    {
        constexpr double footer = 4;
        const std::vector<Break> lines = breakLines();
        std::vector<Extent> extents;
        for (const Break& line : lines)
            extents.push_back(measure(line.first, line.last));
        const double height = m_format->height;
        const auto above = [&](size_t i) {
            return std::max(extents[i].above(), i > 0 ? 3.8 : 0.0) + 0.5;
        };
        const auto below = [&](size_t i) { return extents[i].offsets.back() + staffHeight + extents[i].reaches.back().below + 0.5; };
        // From one top line to the next.
        const auto step = [&](size_t i) {
            return std::max(extents[i].offsets.back() + staffHeight + systemDistance, below(i) + above(i + 1) + 1);
        };
        int page = 0;
        for (size_t first = 0; first < lines.size(); ++page) {
            const double start = page == 0 ? firstTop : 0;
            const double end = height - footer;
            double top = start + above(first);
            size_t last = first;
            while (last + 1 < lines.size() && top + step(last) + below(last + 1) <= end)
                top += step(last++);
            m_out.fits = m_out.fits && top + below(last) <= end;
            const double left = end - top - below(last);
            const bool isLastPage = last + 1 == lines.size();
            const double extra = last == first ? 0 : std::clamp(left / double(last - first), 0.0, isLastPage ? 2.0 : 12.0);
            top = page * height + start + above(first);
            for (size_t i = first; i <= last; ++i) {
                placeSystem(lines[i], extents[i], top);
                if (i < last)
                    top += step(i) + extra;
            }
            first = last + 1;
        }
        m_out.pages = page;
        m_out.pageHeight = height;
        m_out.height = page * height;
        for (int p = 0; p < page && page > 1; ++p) {
            const std::string number = std::to_string(p + 1);
            const std::string text = p == 0 || m_format->part.empty() ? number : m_format->part + ", " + number;
            m_out.labels.push_back({text, {m_out.width / 2, (p + 1) * height - 0.5}, Label::Center, 1.9});
        }
    }

    // Where things will be from left to right on a line of music before it is stretched. The stretching
    // only moves them apart, so what does not touch here will not touch on the page either.
    struct Natural {
        int first;
        std::vector<double> bars = {};                 // where each starts, and where the last one ends
        std::vector<std::vector<double>> columns = {}; // of each bar
    };

    Natural naturalPlaces(int first, int last) const
    {
        Natural out{first};
        double x = 0;
        for (int bar = first; bar < last; ++bar) {
            out.bars.push_back(x);
            out.columns.emplace_back();
            if (m_joined[size_t(bar)] == 0)
                continue;
            x += bar > first ? signatureWidth(bar, false) : 0;
            double at = x + 1.2;
            for (const Column& c : m_columns[bar]) {
                at += c.before;
                out.columns.back().push_back(at);
                at += c.space + c.after;
            }
            x += naturalWidth(bar);
        }
        out.bars.push_back(x);
        return out;
    }

    double naturalX(const Natural& natural, Moment at) const
    {
        const size_t i = size_t(std::max(0, at.bar - natural.first));
        if (at.bar < natural.first || i >= natural.columns.size())
            return at.bar < natural.first ? 0 : natural.bars.back();
        const std::vector<double>& places = natural.columns[i];
        for (size_t c = places.size(); c-- > 0;) {
            const Fraction start = m_columns[at.bar][c].start;
            if (start > at.offset)
                continue;
            const bool isLast = c + 1 == places.size();
            const Fraction end = isLast ? m_score.barInfo[at.bar].length() : m_columns[at.bar][c + 1].start;
            const double endX = isLast ? natural.bars[i + 1] : places[c + 1];
            return places[c] + (endX - places[c]) * ((at.offset - start) / (end - start)).toDouble();
        }
        return natural.bars[i];
    }

    // Notes with all that is on them, or something else that markings have to keep away from.
    struct Obstacle {
        double from;
        double to;
        double above; // how far it reaches out of the staff
        double below;
    };

    // How far everything reaches above and below a staff, and the lines on which words and signs stand.
    struct Reach {
        double above = 0;
        double below = 0;
        double chords = 0;   // baselines, counted from the top line
        double dynamics = 0;
        std::array<double, maxVoices> lyrics = {};
        double ottavaAbove = 0;
        double ottavaBelow = 0;
        double texts = 0;
        double pedal = 0;
        std::vector<Obstacle> obstacles = {};

        double aboveBetween(double from, double to) const { return between(from, to, &Obstacle::above); }
        double belowBetween(double from, double to) const { return between(from, to, &Obstacle::below); }
        double between(double from, double to, double Obstacle::*side) const
        {
            double out = 0;
            for (const Obstacle& o : obstacles)
                out = o.to > from && o.from < to ? std::max(out, o.*side) : out;
            return out;
        }
    };

    // The notes of one bar.
    void addObstacles(int staff, int bar, const std::vector<double>& places, double barEnd, Reach& reach) const
    {
        const BarPlan& plan = m_plans[bar][staff];
        for (const VoicePlan& v : plan.voices) {
            const size_t first = reach.obstacles.size();
            for (size_t i = 0; i < v.items.size(); ++i) {
                const Item& item = v.items[i];
                const size_t column = size_t(std::ranges::find(m_columns[bar], item.start, &Column::start) - m_columns[bar].begin());
                const double x = places[column] + item.shift;
                Obstacle o{item.graces.empty() ? x - 0.4 : places[column] - m_columns[bar][column].before, x + 1.7, 0, 0};
                // Triplet numbers go at the stems; most other signs at the heads.
                double moreAbove = item.event->triplet && item.stemUp ? 2 : 0;
                double moreBelow = item.event->triplet && !item.stemUp ? 2 : 0;
                double moved = 0;
                const auto sign = [&](Articulation articulation, double size) {
                    if (!(item.event->articulations & articulation))
                        return;
                    (articulationAbove(articulation, item, plan.shared()) ? moreAbove : moreBelow) += size;
                    moved = std::max(moved, std::abs(item.event->liftOf(articulation) * liftStep));
                };
                for (const auto& [articulation, symbol] : articulationSymbols)
                    sign(articulation, articulation == Fermata ? 2 : 1.2);
                for (const OrnamentSymbol& ornament : ornamentSymbols)
                    sign(ornament.ornament, ornament.above + ornament.below + 0.6);
                if (item.event->articulations & ornaments) {
                    for (const auto& alter : {item.event->ornamentAbove, item.event->ornamentBelow}) {
                        const auto [up, down] = smallAccidentalHeight(alter);
                        (articulationAbove(Trill, item, plan.shared()) ? moreAbove : moreBelow) += up + down;
                    }
                }
                if (!item.event->fingering.empty()) {
                    (fingeringAbove(staff, item, plan.shared()) ? moreAbove : moreBelow) += fingersOf(item.event->fingering).size() * fingerHeight + 0.4;
                    moved = std::max(moved, std::abs(item.event->fingeringLift * liftStep));
                }
                for (const GraceItem& grace : item.graces) {
                    const bool up = graceStemsUp(item, plan.shared());
                    o.above = std::max(o.above, -(yOf(item, grace.pitches.back()) - (up ? graceStem + 0.4 : 0.8)));
                    o.below = std::max(o.below, yOf(item, grace.pitches.front()) + (up ? 1.4 : graceStem + 0.4) - staffHeight);
                }
                if (item.event->isRest()) {
                    o.above = std::max(o.above, moreAbove);
                    o.below = std::max(o.below, moreBelow);
                } else {
                    const double stem = stemLength + 0.4 + tremoloRoom(item);
                    o.above = std::max(o.above, -(highestY(staff, item) - (item.stemUp ? stem : 1)) + moreAbove);
                    o.below = std::max(o.below, lowestY(staff, item) + (item.stemUp ? 1 : stem) - staffHeight + moreBelow);
                }
                if (plan.slurAbove || plan.slurBelow) {
                    o.above += plan.slurAbove ? 1.9 : 0;
                    o.below += plan.slurBelow ? 1.9 : 0;
                    o.to = std::max(o.to, i + 1 < v.items.size() ? places[column] + m_columns[bar][column].space : barEnd);
                }
                reach.above = std::max(reach.above, o.above + moved);
                reach.below = std::max(reach.below, o.below + moved);
                reach.obstacles.push_back(o);
            }
            // A beam or a bracket goes past all its notes at one height.
            for (size_t i = 1; i < v.items.size(); ++i) {
                const Item& a = v.items[i - 1];
                const Item& b = v.items[i];
                if (!(a.beamGroup >= 0 && a.beamGroup == b.beamGroup) && !(a.event->triplet && a.event->triplet == b.event->triplet))
                    continue;
                Obstacle& now = reach.obstacles[first + i];
                const Obstacle& before = reach.obstacles[first + i - 1];
                now = {before.from, now.to, std::max(before.above, now.above), std::max(before.below, now.below)};
            }
        }
    }

    Reach reachOf(int staff, const Natural& natural, int first, int last) const
    {
        Reach reach;
        for (int bar = first; bar < last; ++bar) {
            const size_t i = size_t(bar - first);
            if (const int joined = m_joined[size_t(bar)]; joined == 1)
                addObstacles(staff, bar, natural.columns[i], natural.bars[i + 1], reach);
            else if (joined > 1) {
                reach.obstacles.push_back({natural.bars[i], natural.bars[i + 1], 3, 0});
                reach.above = std::max(reach.above, 3.0);
            }
        }
        // First where everything stands on this line of music.
        const Kinds& kinds = m_kinds[size_t(staff)];
        reach.chords = chordsHeight;
        reach.dynamics = dynamicsHeight;
        bool dynamics = false;
        const auto eachMark = [&](const std::function<void(const Mark&, double)>& use) {
            for (int bar = first; bar < last; ++bar) {
                for (const Mark& mark : m_score.bar(staff, bar).marks)
                    use(mark, naturalX(natural, {bar, mark.at}));
            }
        };
        const auto eachSpan = [&](const std::function<void(const Span&, double, double)>& use) {
            for (const Span& s : m_spans) {
                if (s.staff == staff && s.start.bar < last && s.end > Moment{first, 0})
                    use(s, naturalX(natural, s.start), naturalX(natural, s.end));
            }
        };
        const auto eachHairpin = [&](const std::function<void(const Span&)>& use) {
            eachSpan([&](const Span& s, double, double) {
                if (s.mark.isHairpin())
                    use(s);
            });
        };
        const auto eachLyric = [&](const std::function<void(const Item&, int, double)>& use) {
            for (int bar = first; bar < last; ++bar) {
                for (const VoicePlan& v : m_plans[bar][staff].voices) {
                    for (const Item& item : v.items) {
                        if (item.event->verseCount() > 0)
                            use(item, v.voice, naturalX(natural, {bar, item.start}));
                    }
                }
            }
        };
        // What stands on a line is in the way of the lines further out.
        std::vector<Obstacle> placed;
        const auto settle = [&] {
            reach.obstacles.insert(reach.obstacles.end(), placed.begin(), placed.end());
            placed.clear();
        };
        eachMark([&](const Mark& mark, double x) {
            if (mark.kind != Mark::Chord)
                return;
            const double width = textWidth(chordText(mark.text), chordSize);
            reach.chords = std::max(reach.chords, reach.aboveBetween(x - 0.3, x + width + 0.3) + 0.6);
            placed.push_back({x - 0.3, x + width + 0.3, 0, 0});
        });
        for (Obstacle& o : placed)
            o.above = reach.chords + 1.5;
        settle();
        reach.ottavaAbove = reach.texts = kinds.chords ? chordsHeight + tempoOverChords : ottavaHeight;
        reach.ottavaBelow = ottavaBelowHeight;
        for (const bool above : {true, false}) {
            double& line = above ? reach.ottavaAbove : reach.ottavaBelow;
            eachSpan([&](const Span& s, double from, double to) {
                if (!s.isOttava(above))
                    return;
                to = std::max(to, from + ottavaSymbol(s.mark.text).width + 0.5);
                line = std::max(line, above ? reach.aboveBetween(from - 0.3, to) + 0.7 : reach.belowBetween(from - 0.3, to) + 2);
                placed.push_back({from - 0.3, to, 0, 0});
            });
            for (Obstacle& o : placed)
                (above ? o.above : o.below) = line + (above ? 1.6 : 0.2);
            settle();
        }
        eachMark([&](const Mark& mark, double x) {
            if (mark.kind != Mark::Text)
                return;
            const double width = textWidth(mark.text, textSize);
            reach.texts = std::max(reach.texts, reach.aboveBetween(x - 0.3, x + width + 0.3) + 0.8);
            placed.push_back({x - 0.3, x + width + 0.3, 0, 0});
        });
        for (Obstacle& o : placed)
            o.above = reach.texts + 1.5;
        settle();
        eachMark([&](const Mark& mark, double x) {
            if (mark.kind == Mark::Dynamic) {
                dynamics = true;
                reach.dynamics = std::max(reach.dynamics, reach.belowBetween(x - 1.2, x + dynamicWidth(mark.text)) + 2);
            }
        });
        eachHairpin([&](const Span& h) {
            dynamics = true;
            reach.dynamics = std::max(reach.dynamics, reach.belowBetween(naturalX(natural, h.start), naturalX(natural, h.end)) + 1.7);
        });
        const double standard = kinds.dynamics ? dynamicsHeight + lyricsUnderDynamics : lyricsHeight;
        std::array<int, maxVoices> rows = {};
        double lastRow = 0;
        for (int voice = 0, row = 0; voice < maxVoices; ++voice) {
            rows[size_t(voice)] = row;
            double& line = reach.lyrics[size_t(voice)];
            line = std::max(standard + row * lyricsUnderLyrics, dynamics ? reach.dynamics + lyricsUnderDynamics + row * lyricsUnderLyrics : 0.0);
            eachLyric([&](const Item& item, int v, double x) {
                const double half = std::max(0.8, lyricWidth(*item.event) / 2);
                // Every row goes along with the lowest one above it.
                if (v <= voice)
                    line = std::max(line, reach.belowBetween(x + 0.65 - half, x + 0.65 + half) + 1.9 + (row - rows[size_t(v)]) * lyricsUnderLyrics);
            });
            row += kinds.verses[size_t(voice)];
            lastRow = row > 0 ? std::max(lastRow, line + (kinds.verses[size_t(voice)] - 1) * lyricsUnderLyrics) : 0;
        }
        reach.pedal = lastRow > 0 ? lastRow + pedalUnderOthers
            : kinds.dynamics    ? std::max(dynamicsHeight, dynamics ? reach.dynamics : 0) + pedalUnderOthers
                                : pedalHeight;
        eachSpan([&](const Span& s, double from, double to) {
            if (s.mark.kind == Mark::Pedal)
                reach.pedal = std::max(reach.pedal, reach.belowBetween(from - 0.3, std::max(to, from + 4)) + 2.2);
        });
        // Then how far that reaches, with what the user moved away.
        const auto cover = [&](double y, int lift, double up, double down) { // heights below the staff
            y -= lift * liftStep;
            reach.above = std::max(reach.above, up - y - staffHeight);
            reach.below = std::max(reach.below, y + down);
        };
        eachMark([&](const Mark& mark, double) {
            if (mark.kind == Mark::Chord)
                cover(-staffHeight - reach.chords, mark.lift, 1.8, 0.5);
            else if (mark.kind == Mark::Dynamic)
                cover(reach.dynamics, mark.lift, 1.7, 0.8);
            else if (mark.kind == Mark::Text)
                cover(-staffHeight - reach.texts, mark.lift, 1.7, 0.6);
        });
        eachSpan([&](const Span& s, double, double) {
            if (s.mark.isHairpin())
                cover(reach.dynamics, s.mark.lift, 1.4, 0.8);
            else if (s.mark.kind == Mark::Pedal)
                cover(reach.pedal, s.mark.lift, 1.8, 0.2);
            else
                cover(s.isOttava(true) ? -staffHeight - reach.ottavaAbove : reach.ottavaBelow, s.mark.lift, 1.7, 0.2);
        });
        eachLyric([&](const Item& item, int voice, double) {
            cover(reach.lyrics[size_t(voice)], item.event->lyricLift, 1.5, 0.6);
            cover(reach.lyrics[size_t(voice)] + (item.event->verseCount() - 1) * lyricsUnderLyrics, item.event->lyricLift, 1.5, 0.6);
        });
        reach.chords = -reach.chords;
        reach.ottavaAbove = -reach.ottavaAbove;
        reach.texts = -reach.texts;
        reach.ottavaBelow += staffHeight;
        reach.pedal += staffHeight;
        reach.dynamics += staffHeight;
        for (double& line : reach.lyrics)
            line += staffHeight;
        return reach;
    }

    static double dynamicWidth(const std::string& text)
    {
        const auto symbol = dynamicSymbol(text);
        return symbol ? symbol->right : textWidth(text, textSize);
    }

    // Whether anything stands above the first staff that is for all of them.
    bool hasTempoLine(int first, int last) const
    {
        for (int bar = first; bar < last; ++bar) {
            if (m_score.barInfo[bar].tempo > 0 || m_score.barInfo[bar].rehearsal || !m_score.barInfo[bar].text.empty())
                return true;
        }
        return false;
    }

    // How high a line of music is, before it has a place.
    struct Extent {
        std::vector<Reach> reaches;
        std::vector<double> offsets; // of each staff's top line from the first one
        bool tempoLine;
        double tempo = 0;    // the baseline, above the first top line
        double tempoTop = 0;
        double above() const { return tempoLine ? std::max(reaches[0].above, tempoTop) : reaches[0].above; }
        double endings = 0; // baselines, counted from the first top line
        double signs = 0;
    };

    // Words and signs at the end of a bar, from left to right.
    std::vector<std::string> wordsAfter(int bar) const
    {
        const BarInfo& info = m_score.barInfo[bar];
        std::vector<std::string> out;
        if (info.repeatEnd > 2)
            out.push_back(std::to_string(info.repeatEnd) + "\u00D7");
        for (Sign sign : {ToCoda, Fine}) {
            if (info.signs & sign)
                out.push_back(signText(sign));
        }
        if (info.jump != Jump::None)
            out.push_back(jumpText(info.jump));
        return out;
    }

    Extent measure(int first, int last) const
    {
        Extent out;
        out.tempoLine = hasTempoLine(first, last);
        const Natural natural = naturalPlaces(first, last);
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            Reach reach = reachOf(staff, natural, first, last);
            if (staff == 0) {
                // Endings, and above them signs such as D.C. al Fine, stand between the music and the tempo.
                bool endings = false;
                bool signs = false;
                std::vector<bool> taken; // the bars that have some
                for (int bar = first; bar < last; ++bar) {
                    endings = endings || m_score.barInfo[bar].endings;
                    signs = signs || m_score.barInfo[bar].signs & unsigned(Segno | Coda) || !wordsAfter(bar).empty();
                    taken.push_back(m_score.barInfo[bar].endings || m_score.barInfo[bar].signs & unsigned(Segno | Coda) || !wordsAfter(bar).empty());
                }
                if (endings) {
                    out.endings = -std::max(reach.above, 1.0) - 0.6;
                    reach.above = -out.endings + 2.4;
                }
                if (signs) {
                    out.signs = -std::max(reach.above, 1.0) - 0.8;
                    reach.above = -out.signs + 2.4;
                }
                measureTempo(out, reach, natural, last, taken);
            }
            out.offsets.push_back(staff == 0 ? 0
                                             : out.offsets.back() + staffHeight
                    + std::max(staffDistance, out.reaches.back().below + reach.above + clearance));
            out.reaches.push_back(reach);
        }
        return out;
    }

    // Tempos and rehearsal marks share one line above the first staff.
    void measureTempo(Extent& out, const Reach& reach, const Natural& natural, int last, const std::vector<bool>& taken) const
    {
        bool chords = false;
        for (int bar = natural.first; bar < last; ++bar)
            chords = chords || std::ranges::any_of(m_score.bar(0, bar).marks, [](const Mark& m) { return m.kind == Mark::Chord; });
        out.tempo = std::max({tempoHeight, m_kinds[0].chords ? chordsHeight + tempoOverChords : 0, chords ? tempoOverChords - reach.chords : 0});
        for (int bar = natural.first; bar < last; ++bar) {
            const double x = natural.bars[size_t(bar - natural.first)];
            const double width = tempoWidth(bar);
            if (width <= 0)
                continue;
            out.tempo = std::max(out.tempo, reach.aboveBetween(x - 0.5, x + width + 0.5) + 1);
            // Over endings and signs only where they are. Words at the end of a bar can reach into earlier ones.
            for (size_t i = 0; i < taken.size(); ++i) {
                const double end = natural.bars[i + 1];
                double wide = 2.5; // for a sign of the next bar
                for (const std::string& words : wordsAfter(natural.first + int(i)))
                    wide += textWidth(words, textSize) + 1;
                if (taken[i] && std::min(natural.bars[i] - 1, end - wide) < x + width + 0.5 && end + 1 > x - 0.5)
                    out.tempo = std::max(out.tempo, reach.above + 1);
            }
        }
        for (int bar = natural.first; bar < last; ++bar) {
            const BarInfo& info = m_score.barInfo[bar];
            const int lift = std::max({0, info.tempo > 0 ? info.tempoLift : 0, info.rehearsal ? info.rehearsalLift : 0, info.text.empty() ? 0 : info.textLift});
            out.tempoTop = std::max(out.tempoTop, out.tempo + 2.4 + lift * liftStep);
        }
    }

    void placeSystem(const Break& place, const Extent& extent, double top)
    {
        const auto [first, last, left, musicStart, stretch] = place;
        const int staves = m_score.staffCount();
        const bool tempoLine = extent.tempoLine;
        std::vector<double> tops;
        for (double offset : extent.offsets)
            tops.push_back(top + offset);
        const auto staffTop = [&](int staff) { return tops[staff]; };
        const std::vector<Reach>& reaches = extent.reaches;
        m_reaches.push_back(reaches);
        const double bottom = tops.back() + staffHeight;
        const int system = int(m_out.systems.size());
        m_out.systems.push_back(
            {first, last - 1, top, bottom, top - extent.above(), bottom + reaches.back().below, tops});
        for (int staff = 0; staff < staves; ++staff) {
            System::Lines lines{tops[size_t(staff)] + reaches[size_t(staff)].chords, tops[size_t(staff)] + reaches[size_t(staff)].dynamics, {}};
            for (size_t voice = 0; voice < lines.lyrics.size(); ++voice)
                lines.lyrics[voice] = tops[size_t(staff)] + reaches[size_t(staff)].lyrics[voice];
            lines.ottavaAbove = tops[size_t(staff)] + reaches[size_t(staff)].ottavaAbove;
            lines.ottavaBelow = tops[size_t(staff)] + reaches[size_t(staff)].ottavaBelow;
            lines.texts = tops[size_t(staff)] + reaches[size_t(staff)].texts;
            lines.pedal = tops[size_t(staff)] + reaches[size_t(staff)].pedal;
            m_out.systems.back().lines.push_back(lines);
        }
        m_out.systems.back().tempo = top - extent.tempo;

        double x = musicStart;
        for (int bar = first; bar < last; ++bar) {
            m_out.barStart[bar] = x;
            const int joined = m_joined[size_t(bar)];
            if (joined == 0) {
                m_out.musicStart[bar] = m_out.barEnd[bar] = x;
                continue;
            }
            if (bar > first) {
                placeSignatures(bar, false, x, tops);
                x += signatureWidth(bar, false);
            }
            if (m_score.barInfo[bar].repeatStart)
                placeRepeat(x - repeatRoom, true, tops);
            m_out.musicStart[bar] = x;
            const double barWidth = naturalWidth(bar) * stretch;
            double at = x + 1.2;
            double fixed = 1.2 + (joined > 1 ? 0 : endRoom(bar));
            double flexible = 0;
            for (const Column& c : m_columns[bar]) {
                fixed += c.before + c.after;
                flexible += c.space;
            }
            const double scale = (barWidth - fixed) / flexible;
            for (Column& c : m_columns[bar]) {
                at += c.before;
                c.x = at;
                at += c.space * scale + c.after;
            }
            x += barWidth;
            m_out.barEnd[bar] = x;
            for (int staff = 0; staff < staves; ++staff) {
                if (joined > 1)
                    placeJoinedRest(bar, joined, staffTop(staff));
                else
                    placeBar(staff, bar, system, staffTop(staff));
            }
            placeClefsBefore(bar + joined, x, tops);
            const bool final = bar + joined == m_score.barCount();
            if (m_score.barInfo[bar + joined - 1].repeatEnd) {
                placeRepeat(x, false, tops);
            } else if (final) {
                line({x - 0.275, top}, {x - 0.275, bottom}, thickBarlineWidth);
                line({x - 1.01, top}, {x - 1.01, bottom}, barlineWidth);
            } else {
                line({x, top}, {x, bottom}, barlineWidth);
            }
        }

        if (staves > 1)
            line({left, top}, {left, bottom}, barlineWidth);
        if (first > 0)
            m_out.labels.push_back({std::to_string(m_score.barNumber(first)), {left, top - 2.2}, Label::Left, 1.6});
        placeSignatures(first, true, left + 4, tops);
        placeEndings(first, last, top + extent.endings);
        placeSigns(first, last, top + extent.signs);
        if (tempoLine) {
            for (int bar = first; bar < last; ++bar)
                placeTempo(bar, system, bar == 0 ? left : m_out.barStart[bar] + (bar == first ? 0 : 0.5), top - extent.tempo);
        }
        for (int staff = 0; staff < staves; ++staff) {
            const double y = staffTop(staff);
            for (int i = 0; i < 5; ++i)
                line({left, y + i}, {x, y + i}, staffLineWidth);
            const Instrument& instrument = m_score.staves[staff]->instrument;
            const auto [symbol, clefLine] = clefSymbol(m_barClefs[size_t(staff)][size_t(first)]);
            glyph(symbol, {left + 0.7, y + clefLine});
            // The staves of one instrument share a brace and a name.
            int lastOfPart = staff;
            while (lastOfPart + 1 < staves && m_score.staves[lastOfPart + 1]->part == m_score.staves[staff]->part)
                ++lastOfPart;
            if (staff > 0 && m_score.staves[staff - 1]->part == m_score.staves[staff]->part)
                continue;
            const double partBottom = staffTop(lastOfPart) + staffHeight;
            if (lastOfPart > staff) {
                const double scale = (partBottom - y) / 4;
                m_out.glyphs.push_back({brace, {left - 0.3 - 0.25 * scale, partBottom}, 0, scale, 0});
            }
            if (first == 0 && hasLabels()) {
                m_out.labels.push_back({instrument.name, {left - (lastOfPart > staff ? 2.2 : 1), (y + partBottom) / 2 + 0.7},
                                        Label::Right, textSize});
            }
        }
    }

    // A thick and a thin line and dots, to the right of `x` for a start and to the left of it for an end.
    void placeRepeat(double x, bool start, const std::vector<double>& tops)
    {
        const double side = start ? 1 : -1;
        const double bottom = tops.back() + staffHeight;
        line({x + side * 0.25, tops[0]}, {x + side * 0.25, bottom}, thickBarlineWidth);
        line({x + side * 0.85, tops[0]}, {x + side * 0.85, bottom}, barlineWidth);
        for (double top : tops) {
            for (double y : {1.5, 2.5})
                glyph(dotSymbol, {start ? x + 1.2 : x - 1.6, top + y});
        }
    }

    // The clefs that hold from a bar on stand at the end of the bar before it, even on the line before.
    void placeClefsBefore(int bar, double x, const std::vector<double>& tops)
    {
        if (!clefChanges(bar))
            return;
        x -= (m_score.barInfo[bar - 1].repeatEnd ? repeatRoom : 0) + smallClefRoom;
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            const std::vector<ClefChange>& clefs = m_score.bar(staff, bar).clefs;
            if (!clefs.empty() && clefs[0].at == Fraction(0))
                placeSmallClef(clefs[0].clef, x, tops[staff]);
        }
    }

    void placeSmallClef(Clef clef, double x, double top)
    {
        const auto [symbol, clefLine] = clefSymbol(clef);
        m_out.glyphs.push_back({symbol, {x + 0.2, top + clefLine}, 0, smallClefScale, 0});
    }

    // Brackets with a number, which end with a hook where the music goes back.
    void placeEndings(int first, int last, double y)
    {
        for (int bar = first; bar < last;) {
            const BarInfo& info = m_score.barInfo[bar];
            if (!info.endings) {
                ++bar;
                continue;
            }
            const auto [from, to] = barsOfEnding(m_score, bar);
            const int end = std::min(to, last);
            const double left = m_out.barStart[bar] + (m_out.musicStart[bar] > m_out.barStart[bar] ? 0.3 : 0.15);
            const double right = m_out.barEnd[end - 1] - 0.3;
            line({left, y - 2}, {right, y - 2}, thinLineWidth);
            if (bar == from) {
                line({left, y - 2.06}, {left, y}, thinLineWidth);
                m_out.labels.push_back({endingsText(info.endings) + ".", {left + 0.6, y - 0.1}, Label::Left, endingSize, true});
            }
            if (end == to && m_score.barInfo[to - 1].repeatEnd)
                line({right, y - 2.06}, {right, y}, thinLineWidth);
            bar = end;
        }
    }

    void placeSigns(int first, int last, double y)
    {
        for (int bar = first; bar < last; ++bar) {
            double x = m_out.barStart[bar] - 0.8;
            for (const auto& [sign, symbol, scale, below] : {std::tuple(Segno, segnoSign, 0.66, 0.0), std::tuple(Coda, codaSign, 0.72, 0.33)}) {
                if (!(m_score.barInfo[bar].signs & sign))
                    continue;
                m_out.glyphs.push_back({symbol, {x, y - below}, 0, scale, 0});
                x += 3;
            }
            const bool signNext = bar + 1 < last && m_score.barInfo[bar + 1].signs & unsigned(Segno | Coda);
            double right = m_out.barEnd[bar] - (signNext ? 1.5 : 0);
            const std::vector<std::string> words = wordsAfter(bar);
            for (size_t i = words.size(); i-- > 0;) {
                m_out.labels.push_back({words[i], {right, y}, Label::Right, textSize});
                right -= textWidth(words[i], textSize) + 1;
            }
        }
    }

    double rehearsalWidth(int bar) const
    {
        return m_score.barInfo[bar].rehearsal ? textWidth(m_score.rehearsalMark(bar), rehearsalSize, true) + 1.2 : 0;
    }
    std::string speedText(int bar) const { return "= " + std::to_string(int(std::lround(m_score.barInfo[bar].tempo))); }
    double tempoTextWidth(int bar) const
    {
        const std::string& text = m_score.barInfo[bar].tempoText;
        return text.empty() ? 0 : textWidth(text, tempoSize, true) + 1;
    }
    static constexpr double tempoNoteWidth = 1.7;

    // Of the rehearsal mark, the tempo and the text for everybody together.
    double tempoWidth(int bar) const
    {
        const std::string& text = m_score.barInfo[bar].text;
        const double marks = tempoAndBoxWidth(bar);
        return text.empty() ? marks : marks + (marks > 0 ? 1.2 : 0) + textWidth(text, textSize);
    }
    double tempoAndBoxWidth(int bar) const
    {
        const double box = rehearsalWidth(bar);
        if (m_score.barInfo[bar].tempo <= 0)
            return box;
        return (box > 0 ? box + 1 : 0) + tempoTextWidth(bar) + tempoNoteWidth + textWidth(speedText(bar), tempoSize, true);
    }

    void placeTempo(int bar, int system, double x, double standard)
    {
        const BarInfo& info = m_score.barInfo[bar];
        // In a narrow last bar it starts earlier, so that it stays on the page.
        x = std::max(m_margin, std::min(x, m_out.width - m_margin - tempoWidth(bar)));
        if (!info.text.empty()) {
            const double marks = tempoAndBoxWidth(bar);
            const double from = x + marks + (marks > 0 ? 1.2 : 0);
            const double y = standard - info.textLift * liftStep;
            m_out.labels.push_back({info.text, {from, y}, Label::Left, textSize});
            m_out.marks.push_back({{MarkRef::BarText, 0, 0, {bar, 0}}, system, from, y, standard, from, y - 1.6, from + textWidth(info.text, textSize), y + 0.5});
        }
        if (info.rehearsal) {
            const double width = rehearsalWidth(bar);
            const double y = standard - info.rehearsalLift * liftStep;
            m_out.labels.push_back({m_score.rehearsalMark(bar), {x + width / 2, y}, Label::Center, rehearsalSize, true});
            line({x, y + 0.6}, {x + width, y + 0.6}, thinLineWidth);
            line({x, y - 2.3}, {x + width, y - 2.3}, thinLineWidth);
            line({x, y - 2.36}, {x, y + 0.66}, thinLineWidth);
            line({x + width, y - 2.36}, {x + width, y + 0.66}, thinLineWidth);
            m_out.marks.push_back({{MarkRef::Rehearsal, 0, 0, {bar, 0}}, system, x, y, standard, x, y - 2.36, x + width, y + 0.66});
            x += width + 1;
        }
        if (info.tempo <= 0)
            return;
        const double y = standard - info.tempoLift * liftStep;
        const double left = x;
        if (!info.tempoText.empty())
            m_out.labels.push_back({info.tempoText, {x, y}, Label::Left, tempoSize, true});
        x += tempoTextWidth(bar);
        m_out.glyphs.push_back({tempoQuarter, {x, y}, 0, tempoNoteScale, 0});
        x += tempoNoteWidth;
        m_out.labels.push_back({speedText(bar), {x, y}, Label::Left, tempoSize, true});
        x += textWidth(speedText(bar), tempoSize, true);
        m_out.marks.push_back({{MarkRef::Tempo, 0, 0, {bar, 0}}, system, left, y, standard, left, y - 2.4, x, y + 0.6});
    }

    // x of any moment in a bar, between the columns too.
    double columnX(int bar, Fraction at) const
    {
        const std::vector<Column>& columns = m_columns[bar];
        for (size_t i = columns.size(); i-- > 0;) {
            if (columns[i].start > at)
                continue;
            const bool isLast = i + 1 == columns.size();
            const Fraction end = isLast ? m_score.barInfo[bar].length() : columns[i + 1].start;
            const double endX = isLast ? musicEnd(bar) : columns[i + 1].x;
            return columns[i].x + (endX - columns[i].x) * ((at - columns[i].start) / (end - columns[i].start)).toDouble();
        }
        return m_out.musicStart[bar];
    }

    void placeMarks(int staff, int bar, int system, double top)
    {
        const Reach& reach = m_reaches.back()[staff];
        for (const Mark& mark : m_score.bar(staff, bar).marks) {
            if (mark.hasLength())
                continue;
            double x = columnX(bar, mark.at);
            const bool chord = mark.kind == Mark::Chord;
            const MarkRef ref{chord ? MarkRef::Chord : mark.kind == Mark::Text ? MarkRef::Text : MarkRef::Dynamic, staff, 0, {bar, mark.at}};
            const double standard = top + (chord ? reach.chords : mark.kind == Mark::Text ? reach.texts : reach.dynamics);
            const double y = standard - mark.lift * liftStep;
            if (chord) {
                const std::string text = writtenChord(staff, bar, mark.text);
                m_out.labels.push_back({text, {x, y}, Label::Left, chordSize});
                m_out.marks.push_back({ref, system, x, y, standard, x, y - 1.7, x + textWidth(text, chordSize), y + 0.4});
            } else if (mark.kind == Mark::Text) {
                const double width = textWidth(mark.text, textSize);
                const double start = std::max(m_margin, std::min(x, m_out.width - m_margin - width)); // on the page
                m_out.labels.push_back({mark.text, {start, y}, Label::Left, textSize});
                m_out.marks.push_back({ref, system, x, y, standard, start, y - 1.6, start + width, y + 0.5});
            } else {
                const auto symbol = dynamicSymbol(mark.text);
                if (symbol)
                    glyph(symbol->symbol, {x, y});
                else
                    m_out.labels.push_back({mark.text, {x, y}, Label::Left, textSize});
                m_out.marks.push_back({ref, system, x, y, standard, x + (symbol ? symbol->left : 0), y - 1.7, x + dynamicWidth(mark.text), y + 0.8});
            }
        }
        // The part of each crescendo, 8va line and pedal that is in this bar.
        for (const Span& s : m_spans) {
            if (s.staff != staff || std::max(s.start, Moment{bar, 0}) >= std::min(s.end, Moment{bar + 1, 0}))
                continue;
            if (s.mark.isHairpin())
                placeHairpin(s, bar, system, top + reach.dynamics - 0.6);
            else if (s.mark.kind == Mark::Pedal)
                placePedal(s, bar, system, top + reach.pedal);
            else
                placeOttava(s, bar, system, top + (s.isOttava(true) ? reach.ottavaAbove : reach.ottavaBelow));
        }
    }

    // Adds the part of a marking in one bar to the part before it on the same line.
    void addPart(const MarkRef& ref, int system, double x, double y, double standard, double left, double top, double right, double bottom, bool continued)
    {
        const auto known = std::ranges::find_if(m_out.marks, [&](const PlacedMark& m) { return m.system == system && m.ref == ref; });
        if (known != m_out.marks.end())
            known->right = right;
        else
            m_out.marks.push_back({ref, system, x, y, standard, left, top, right, bottom, continued});
    }

    void placeHairpin(const Span& h, int bar, int system, double standard)
    {
        const Moment barEnd{bar + 1, 0};
        const Moment from = std::max(h.start, Moment{bar, 0});
        const Moment to = std::min(h.end, barEnd);
        const auto open = [&](Moment at) {
            const double part = (distance(m_score, h.start, at) / distance(m_score, h.start, h.end)).toDouble();
            return 0.65 * (h.mark.kind == Mark::Crescendo ? part : 1 - part);
        };
        const bool starts = from == h.start;
        const double left = starts ? columnX(bar, from.offset) + roomForDynamic(h.staff, from, h.mark.lift) : m_out.barStart[bar];
        const double right = to == barEnd ? musicEnd(bar) - (to == h.end ? 0.8 : 0) : columnX(bar, to.offset) - 0.8;
        const double y = standard - h.mark.lift * liftStep;
        if (right <= left)
            return;
        line({left, y - open(from)}, {right, y - open(to)}, thinLineWidth);
        line({left, y + open(from)}, {right, y + open(to)}, thinLineWidth);
        addPart({MarkRef::Hairpin, h.staff, 0, h.start}, system, starts ? columnX(bar, from.offset) : left, y, standard, left, y - 0.8, right, y + 0.8, !starts);
    }

    // "8va" and a dashed line, which ends with a hook towards the staff. Each line of music says it again.
    void placeOttava(const Span& s, int bar, int system, double standard)
    {
        const bool above = s.isOttava(true);
        const Moment barEnd{bar + 1, 0};
        const Moment from = std::max(s.start, Moment{bar, 0});
        const Moment to = std::min(s.end, barEnd);
        const bool starts = from == s.start;
        const bool named = starts || bar == m_out.systems.back().firstBar;
        double left = starts ? columnX(bar, from.offset) - 0.2 : named ? m_out.musicStart[bar] + 0.4 : m_out.barStart[bar];
        const double right = to == barEnd ? musicEnd(bar) - (to == s.end ? 0.4 : 0) : columnX(bar, to.offset) - 0.5;
        const double y = standard - s.mark.lift * liftStep;
        const double lineY = above ? y - 1.45 : y;
        const auto [symbol, width] = ottavaSymbol(s.mark.text);
        if (named)
            glyph(symbol, {left, y});
        addPart({MarkRef::Ottava, s.staff, 0, s.start}, system, left, y, standard, left, y - 1.6, std::max(right, named ? left + width : right), y + 0.1, !starts);
        left += named ? width + 0.4 : 0;
        for (double x = left; x < right; x += 1.2)
            line({x, lineY}, {std::min(x + 0.7, right), lineY}, thinLineWidth);
        if (to == s.end)
            line({std::max(left, right), lineY - (above ? 0.06 : -0.06)}, {std::max(left, right), lineY + (above ? 1.2 : -1.2)}, thinLineWidth);
    }

    // "Ped." where it goes down and a star where it comes up.
    void placePedal(const Span& s, int bar, int system, double standard)
    {
        constexpr double downWidth = 3.92 * pedalScale;
        constexpr double upWidth = 1.89 * pedalScale;
        const double y = standard - s.mark.lift * liftStep;
        const bool starts = s.start.bar == bar;
        const Moment to = std::min(s.end, Moment{bar + 1, 0});
        const double left = starts ? columnX(bar, s.start.offset) - 0.3 : m_out.barStart[bar];
        double right = to == Moment{bar + 1, 0} ? musicEnd(bar) : columnX(bar, to.offset) - 0.4;
        if (starts) {
            m_out.glyphs.push_back({pedalDown, {left, y}, 0, pedalScale, 0});
            right = std::max(right, left + downWidth + (to == s.end ? upWidth + 0.2 : 0));
        }
        if (to == s.end)
            m_out.glyphs.push_back({pedalUp, {right - upWidth, y}, 0, pedalScale, 0});
        addPart({MarkRef::Pedal, s.staff, 0, s.start}, system, left, y, standard, left, y - 1.7, right, y + 0.1, !starts);
    }

    // What a crescendo leaves free for a dynamic at its start, if both are at the same height.
    double roomForDynamic(int staff, Moment at, int lift) const
    {
        for (const Mark& m : m_score.bar(staff, at.bar).marks) {
            if (m.kind == Mark::Dynamic && m.at == at.offset && std::abs(m.lift - lift) < 4)
                return dynamicWidth(m.text) + 0.5;
        }
        return 0;
    }

    // A thick line with the number of bars above it.
    void placeJoinedRest(int bar, int count, double top)
    {
        const double from = m_out.musicStart[bar] + 1.5;
        const double to = m_out.barEnd[bar] - endRoom(bar + count - 1) - 1.5;
        line({from, top + 2}, {to, top + 2}, 0.8);
        line({from, top + 1}, {from, top + 3}, 0.2);
        line({to, top + 1}, {to, top + 3}, 0.2);
        const std::string digits = std::to_string(count);
        double x = (from + to - numberWidth(count)) / 2;
        for (char digit : digits) {
            glyph(timeDigit0 + char32_t(digit - '0'), {x, top - 1.7});
            x += digitWidth(digit - '0');
        }
    }

    void placeBar(int staff, int bar, int system, double top)
    {
        BarPlan& plan = m_plans[bar][staff];
        const double barEnd = musicEnd(bar);
        placeMarks(staff, bar, system, top);
        for (const BarPlan::SmallClef& clef : plan.clefs)
            placeSmallClef(clef.clef, std::ranges::find(m_columns[bar], clef.at, &Column::start)->x - clef.place, top);
        if (!plan.items(0)) {
            const double x = (m_out.musicStart[bar] + barEnd) / 2 - 0.65;
            // With other voices, the empty first one makes room.
            glyph(wholeRest, {x, top + (plan.shared() ? -1 : 1)});
            m_out.slots.push_back({staff, 0, {bar, 0}, system, x, barEnd, top});
        }
        for (VoicePlan& voice : plan.voices)
            placeVoice(staff, bar, system, top, voice, plan.shared());
    }

    void placeVoice(int staff, int bar, int system, double top, VoicePlan& voice, bool shared)
    {
        std::vector<Item>& items = voice.items;
        const auto column = [&](const Item& item) { return std::ranges::find(m_columns[bar], item.start, &Column::start)->x; };
        for (Item& item : items)
            item.x = column(item) + item.shift;
        for (size_t i = 0; i < items.size(); ++i) {
            const Item& item = items[i];
            Slot slot{staff, voice.voice, {bar, item.start}, system, column(item), i + 1 < items.size() ? column(items[i + 1]) : musicEnd(bar), top};
            if (!item.event->isRest()) {
                slot.highest = highestY(staff, item);
                slot.lowest = lowestY(staff, item);
            }
            m_out.slots.push_back(slot);
            if (item.event->isRest())
                placeRest(item, top, shared);
            else
                placeHeads(staff, item, top);
        }
        for (size_t i = 0; i < items.size();) {
            size_t end = i + 1;
            const int group = items[i].beamGroup;
            while (group >= 0 && end < items.size() && items[end].beamGroup == group)
                ++end;
            if (group >= 0)
                placeBeamed(staff, items, i, end, top);
            else
                placeStem(staff, items[i], top);
            i = end;
        }
        for (Item& item : items) {
            placeArticulations(staff, item, {bar, item.start}, top, shared);
            placeGraces(item, column(item), top, shared);
            placeArpeggio(staff, item, {bar, item.start}, column(item), top);
        }
        for (size_t i = 0; i < items.size(); ++i) {
            if (items[i].event->articulations & breaths) {
                const auto next = std::ranges::find(m_columns[bar], i + 1 < items.size() ? items[i + 1].start : Fraction(-1), &Column::start);
                placeBreath(staff, items[i], {bar, items[i].start}, next != m_columns[bar].end() ? next->x - next->before : musicEnd(bar), top, shared);
            }
        }
        for (size_t i = 0; i < items.size();) {
            size_t end = i + 1;
            const Id triplet = items[i].event->triplet;
            while (triplet && end < items.size() && items[end].event->triplet == triplet)
                ++end;
            if (triplet)
                placeTriplet(staff, items, i, end, top);
            i = end;
        }
    }

    // How far up or down a note reaches on one side, with its stem and what is on it.
    double edgeOf(int staff, const Item& item, double top, bool above) const
    {
        if (item.event->isRest())
            return above ? top : top + staffHeight;
        const double notes = top + (above ? highestY(staff, item) - 0.5 : lowestY(staff, item) + 0.5);
        const double stem = item.stemUp == above ? item.tip : notes;
        double edge = above ? std::min(notes, stem) : std::max(notes, stem);
        const auto marked = m_edges.find({item.event->id, above});
        if (marked != m_edges.end())
            edge = above ? std::min(edge, marked->second) : std::max(edge, marked->second);
        return edge;
    }

    void placeTriplet(int staff, const std::vector<Item>& items, size_t first, size_t end, double top)
    {
        const bool above = items[first].stemUp;
        const Item& last = items[end - 1];
        double y = above ? top - 0.6 : top + staffHeight + 0.6;
        bool beamed = items[first].beamGroup >= 0;
        for (size_t i = first; i < end; ++i) {
            const double edge = edgeOf(staff, items[i], top, above) + (above ? -0.7 : 0.7);
            y = above ? std::min(y, edge) : std::max(y, edge);
            beamed = beamed && items[i].beamGroup == items[first].beamGroup;
        }
        const Tone tone = items[first].voice;
        const double left = items[first].x - 0.2;
        const double right = last.x + headWidth(last.event->duration.value) + 0.2;
        const double middle = (left + right) / 2;
        const char32_t number = tupletDigit0 + char32_t(items[first].event->tupletNotes);
        if (beamed) {
            m_out.glyphs.push_back({number, {middle - 0.56, y + (above ? 0 : 1.4)}, 0, 1, tone});
        } else {
            const double hook = above ? 0.8 : -0.8;
            y += above ? -0.5 : 0.5;
            m_out.lines.push_back({{left, y + hook}, {left, y}, stemWidth, tone});
            m_out.lines.push_back({{left, y}, {middle - 1, y}, stemWidth, tone});
            m_out.lines.push_back({{middle + 1, y}, {right, y}, stemWidth, tone});
            m_out.lines.push_back({{right, y}, {right, y + hook}, stemWidth, tone});
            m_out.glyphs.push_back({number, {middle - 0.56, y + 0.7}, 0, 1, tone});
        }
        // A slur over it has to go around.
        for (size_t i = first; i < end; ++i)
            m_edges[{items[i].event->id, above}] = y + (above ? -0.8 : 0.8);
    }

    static bool articulationAbove(Articulation articulation, const Item& item, bool shared)
    {
        if (shared)
            return item.stemUp;
        return articulation == Marcato || articulation == Fermata || articulation & (ornaments | techniques) || !item.stemUp;
    }

    // Above the upper staff of a piano and below the lower one.
    bool fingeringAbove(int staff, const Item& item, bool shared) const
    {
        return shared ? item.stemUp : staff == 0 || m_score.staves[staff - 1]->part != m_score.staves[staff]->part;
    }

    // How much longer a stem is so that its strokes have room, with flags or beams.
    static double tremoloRoom(const Item& item)
    {
        const unsigned signs = item.event->articulations & tremolos;
        if (!signs)
            return 0;
        const int strokes = signs & Tremolo1 ? 1 : signs & Tremolo2 ? 2 : 3;
        return std::max(0.0, 1.1 + strokes * beamStep + flagCount(item.event->duration.value) * beamStep - stemLength);
    }

    // Strokes through the stem, or next to a whole note where its stem would be.
    void placeTremolo(int staff, const Item& item, Moment at, double top)
    {
        const unsigned signs = item.event->articulations & tremolos;
        if (!signs)
            return;
        const int strokes = signs & Tremolo1 ? 1 : signs & Tremolo2 ? 2 : 3;
        const double direction = item.stemUp ? -1 : 1;
        const NoteValue value = item.event->duration.value;
        const StemBase base = stemBase(staff, item, top);
        double x = base.x;
        double y = base.farNote + direction * (1 + strokes * 0.375);
        if (value == NoteValue::Whole) {
            x = item.x + headWidth(value) / 2;
        } else {
            // In the middle of what is free, but near the note rather than near the flags.
            const double free = item.tip - direction * flagCount(value) * beamStep;
            y = item.stemUp ? std::min(y, (base.farNote - 0.5 + free) / 2) : std::max(y, (base.farNote + 0.5 + free) / 2);
        }
        m_out.glyphs.push_back({tremoloStroke1 + char32_t(strokes - 1), {x, y}, item.event->id, 1, item.voice});
        const double half = strokes * 0.375;
        m_out.marks.push_back({{MarkRef::Sign, staff, item.voice, at, signs}, int(m_out.systems.size()) - 1, item.x, y, y, x - 0.6, y - half, x + 0.6, y + half});
        if (value == NoteValue::Whole)
            m_edges[{item.event->id, item.stemUp}] = y + direction * (half + 0.2);
    }

    // A wavy line along the notes, drawn from its start to its arrow.
    void placeArpeggio(int staff, const Item& item, Moment at, double column, double top)
    {
        const unsigned signs = item.event->articulations & arpeggios;
        if (!signs)
            return;
        constexpr double piece = 0.88;
        const double high = top + highestY(staff, item) - 0.7;
        const double low = top + lowestY(staff, item) + 0.7;
        const bool down = signs & ArpeggioDown;
        const int pieces = std::max(3, int(std::ceil((low - high) / piece)));
        const double middle = column - item.arpeggioPlace + 0.5;
        const double length = pieces * piece;
        const double from = (high + low) / 2 + (down ? -length : length) / 2;
        for (int i = 0; i < pieces; ++i) {
            const bool arrow = i + 1 == pieces && signs != unsigned(Arpeggio);
            m_out.glyphs.push_back({arrow ? wavyArrow : wavyPiece, {middle + (down ? -0.33 : 0.33), from + (down ? i : -i) * piece},
                                    item.event->id, 1, item.voice, down ? 90.0 : -90.0});
        }
        const double y = (high + low) / 2;
        m_out.marks.push_back({{MarkRef::Sign, staff, item.voice, at, signs}, int(m_out.systems.size()) - 1, item.x, y, y,
                               middle - 0.4, y - length / 2, middle + 0.4, y + length / 2});
    }

    // At the end of a note, on the upper staff line, or the lower one for a lower voice.
    void placeBreath(int staff, const Item& item, Moment at, double end, double top, bool shared)
    {
        const bool above = !shared || item.stemUp;
        const Articulation sign = item.event->articulations & Caesura ? Caesura : BreathMark;
        const double width = sign == Caesura ? 1.52 : 0.76;
        const double height = sign == Caesura ? 1.96 : 1.28;
        const double standard = above ? top + (sign == Caesura ? 1 : -0.4) : top + staffHeight + (sign == Caesura ? 1 : 1.7);
        const double x = end - width - 0.3;
        const double y = standard - item.event->liftOf(sign) * liftStep;
        m_out.glyphs.push_back({sign == Caesura ? caesuraSign : breathComma, {x, y}, item.event->id, 1, item.voice});
        m_out.marks.push_back({{MarkRef::Sign, staff, item.voice, at, sign}, int(m_out.systems.size()) - 1, item.x, y, standard, x, y - height, x + width, y});
    }

    void placeFingering(int staff, const Item& item, Moment at, double top, bool shared)
    {
        if (item.event->fingering.empty())
            return;
        const std::vector<char> fingers = fingersOf(item.event->fingering);
        const bool above = fingeringAbove(staff, item, shared);
        const double edge = edgeOf(staff, item, top, above);
        const double height = double(fingers.size()) * fingerHeight;
        // The baseline of the lowest one.
        const double standard = above ? std::min(edge, top) - 0.4 : std::max(edge, top + staffHeight) + 0.4 + height - 0.2;
        const double y = standard - item.event->fingeringLift * liftStep;
        const double middle = item.x + headWidth(item.event->duration.value) / 2;
        for (size_t i = 0; i < fingers.size(); ++i) {
            const Point place{middle, y - double(i) * fingerHeight};
            if (fingers[i] >= '0' && fingers[i] <= '9')
                m_out.glyphs.push_back({fingerDigit0 + char32_t(fingers[i] - '0'), {place.x - 0.36, place.y}, item.event->id, 1, item.voice});
            else
                m_out.labels.push_back({std::string(1, fingers[i]), place, Label::Center, 1.7});
        }
        m_out.marks.push_back({{MarkRef::Fingering, staff, item.voice, at}, int(m_out.systems.size()) - 1, item.x, y, standard,
                               middle - 0.5, y - height + 0.2, middle + 0.5, y + 0.1});
        m_edges[{item.event->id, above}] = above ? standard - height + 0.2 : standard;
    }

    void placeArticulations(int staff, const Item& item, Moment at, double top, bool shared)
    {
        if (!item.event->isRest())
            placeTremolo(staff, item, at, top);
        const double middle = item.x + headWidth(item.event->duration.value) / 2;
        for (const auto& [articulation, symbol] : articulationSymbols) {
            if (!(item.event->articulations & articulation))
                continue;
            if (articulation == Fermata) {
                placeFingering(staff, item, at, top, shared);
                placeOrnament(staff, item, at, top, shared);
            }
            const bool above = articulationAbove(articulation, item, shared);
            double y = edgeOf(staff, item, top, above);
            const bool outside = articulation == Marcato || articulation == Fermata || articulation == Accent;
            if (outside)
                y = above ? std::min(y, top) : std::max(y, top + staffHeight);
            // The middle of the sign; inside the staff, in a space and not on a line.
            y += above ? -0.6 : 0.6;
            if (!outside && y > top - 0.4 && y < top + staffHeight + 0.4) {
                const double space = std::floor(y - top) + 0.5;
                y = top + (above ? (space > y - top ? space - 1 : space) : (space < y - top ? space + 1 : space));
            }
            const double half = articulation == Staccato ? 0.156 : articulation == Tenuto ? 0.09 : articulation == Accent ? 0.47 : 0;
            const double width = articulation == Staccato ? 0.312 : articulation == Tenuto ? 1.264 : articulation == Accent ? 1.44 : articulation == Marcato ? 1.18 : 2.488;
            const double height = articulation == Fermata ? 1.5 : articulation == Marcato ? 1.05 : half;
            const double drawn = y - item.event->liftOf(articulation) * liftStep;
            m_out.glyphs.push_back({symbol + (above ? 0 : 1), {middle - width / 2, drawn + (above ? half : -half)}, item.event->id, 1, item.voice});
            placeSignMark(staff, item, at, articulation, y, width, std::max(above ? height : half, 0.3), std::max(above ? half : height, 0.3));
            m_edges[{item.event->id, above}] = y + (above ? -height : height);
        }
        if (!(item.event->articulations & Fermata)) {
            placeFingering(staff, item, at, top, shared);
            placeOrnament(staff, item, at, top, shared);
        }
    }

    void placeSignMark(int staff, const Item& item, Moment at, Articulation sign, double standard, double width, double up, double down)
    {
        const double y = standard - item.event->liftOf(sign) * liftStep;
        const double middle = item.x + headWidth(item.event->duration.value) / 2;
        m_out.marks.push_back({{MarkRef::Sign, staff, item.voice, at, sign}, int(m_out.systems.size()) - 1, item.x, y, standard,
                               middle - width / 2, y - up, middle + width / 2, y + down});
    }

    // Outside the staff, and closer to the note than a fermata.
    void placeOrnament(int staff, const Item& item, Moment at, double top, bool shared)
    {
        for (const OrnamentSymbol& o : ornamentSymbols) {
            if (!(item.event->articulations & o.ornament))
                continue;
            const bool above = articulationAbove(o.ornament, item, shared);
            const double edge = edgeOf(staff, item, top, above);
            // The notes that an ornament adds can have their own accidentals, above and below it.
            const bool ornament = o.ornament & ornaments;
            const std::optional<int> over = ornament ? item.event->ornamentAbove : std::nullopt;
            const std::optional<int> under = ornament ? item.event->ornamentBelow : std::nullopt;
            const auto [overUp, overDown] = smallAccidentalHeight(over);
            const auto [underUp, underDown] = smallAccidentalHeight(under);
            const double up = o.above + overUp + overDown;
            const double down = o.below + underUp + underDown;
            const double y = above ? std::min(edge, top) - 0.5 - down : std::max(edge, top + staffHeight) + 0.5 + up;
            const double middle = item.x + headWidth(item.event->duration.value) / 2;
            m_out.glyphs.push_back({o.symbol, {middle - o.width / 2, y - item.event->liftOf(o.ornament) * liftStep}, item.event->id, 1, item.voice});
            const double drawn = y - item.event->liftOf(o.ornament) * liftStep;
            const auto accidental = [&](int alter, double baseline) {
                m_out.glyphs.push_back({accidentalSymbol(alter), {middle - accidentalWidth(alter) * smallAccidental / 2, baseline}, item.event->id, smallAccidental, item.voice});
            };
            if (over)
                accidental(*over, drawn - o.above - overDown);
            if (under)
                accidental(*under, drawn + o.below + underUp + 0.2);
            placeSignMark(staff, item, at, o.ornament, y, o.width, up, down);
            m_edges[{item.event->id, above}] = above ? y - up : y + down;
        }
    }

    static constexpr double graceStem = 2.4;

    // Up, unless they would run into the voice above.
    static bool graceStemsUp(const Item& item, bool shared) { return !shared || item.stemUp; }

    void placeGraces(const Item& item, double column, double top, bool shared)
    {
        if (item.graces.empty())
            return;
        const std::vector<Grace>& graces = item.event->graces;
        const Id id = item.event->id;
        const Tone tone = item.voice;
        const bool up = graceStemsUp(item, shared);
        const double direction = up ? -1 : 1;
        const double width = headWidth(NoteValue::Quarter) * graceScale;
        struct Stem {
            double x;
            double from;
            double tip;
        };
        std::vector<Stem> stems;
        for (size_t g = 0; g < graces.size(); ++g) {
            const GraceItem& grace = item.graces[g];
            const double x = column - grace.place;
            const double high = top + yOf(item, grace.pitches.back());
            const double low = top + yOf(item, grace.pitches.front());
            for (size_t i = 0; i < grace.pitches.size(); ++i) {
                const double y = yOf(item, grace.pitches[i]);
                const char32_t head = graces[g].value == NoteValue::Whole ? wholeHead : graces[g].value == NoteValue::Half ? halfHead : blackHead;
                m_out.glyphs.push_back({head, {x, top + y}, id, graceScale, tone});
                for (double ledger = -1; ledger >= y; --ledger)
                    line({x - 0.25, top + ledger}, {x + width + 0.25, top + ledger}, 0.13);
                for (double ledger = 5; ledger <= y; ++ledger)
                    line({x - 0.25, top + ledger}, {x + width + 0.25, top + ledger}, 0.13);
                if (const auto& alter = grace.accidentals[i])
                    m_out.glyphs.push_back({accidentalSymbol(*alter), {x - accidentalWidth(*alter) * graceScale - 0.15, top + y}, id, graceScale, tone});
            }
            stems.push_back({up ? x + width - 0.05 : x + 0.05, up ? low : high, up ? high - graceStem : low + graceStem});
        }
        const auto flags = [&](size_t i) { return flagCount(graces[i].value); };
        int beams = flags(0);
        for (size_t i = 1; i < graces.size(); ++i)
            beams = std::min(beams, flags(i));
        const bool beamed = graces.size() > 1 && beams > 0;
        if (beamed) {
            double tip = stems[0].tip;
            for (const Stem& stem : stems)
                tip = up ? std::min(tip, stem.tip) : std::max(tip, stem.tip);
            for (Stem& stem : stems)
                stem.tip = tip;
            for (int level = 0; level < beams; ++level) {
                const double y = tip - direction * (0.15 + level * 0.45);
                m_out.beams.push_back({{stems.front().x - 0.05, y}, {stems.back().x + 0.05, y}, 0.3, tone});
            }
        }
        for (size_t i = 0; i < stems.size(); ++i) {
            const Stem& stem = stems[i];
            if (graces[i].value == NoteValue::Whole)
                continue;
            m_out.lines.push_back({{stem.x, stem.from}, {stem.x, stem.tip}, 0.1, tone});
            if (!beamed && flags(i) > 0)
                m_out.glyphs.push_back({(up ? flagUp8th : flagDown8th) + char32_t(2 * (flags(i) - 1)), {stem.x - 0.05, stem.tip}, id, graceScale, tone});
            if (graces[i].slash && (!beamed || i == 0)) {
                const double y = stem.tip - direction * 1.1;
                m_out.lines.push_back({{stem.x - 0.55, y + 0.45}, {stem.x + 0.75, y - 0.45}, 0.12, tone});
            }
        }
        // A small slur leads to the note, on the side of the heads.
        const double from = top + (up ? yOf(item, item.graces[0].pitches.front()) + 0.6 : yOf(item, item.graces[0].pitches.back()) - 0.6);
        const double to = top + (up ? lowestY(0, item) + 0.8 : highestY(0, item) - 0.8);
        m_out.ties.push_back({{column - item.graces[0].place + width / 2, from}, {item.x + 0.4, to}, !up, 0, tone});
    }

    void placeRest(const Item& item, double top, bool shared)
    {
        if (item.hidden)
            return;
        // Rests of different voices stand above and below each other.
        const double aside = !shared ? 0 : item.stemUp ? -2 : 2;
        const NoteValue value = item.event->duration.value;
        m_out.glyphs.push_back({wholeRest + char32_t(value), {item.x, top + aside + (value == NoteValue::Whole ? 1 : 2)}, item.event->id, 1, item.voice});
        for (int i = 0; i < item.event->duration.dots; ++i)
            m_out.glyphs.push_back({dotSymbol, {item.x + 1.8 + 0.7 * i, top + aside + 1.5}, item.event->id, 1, item.voice});
    }

    void placeHeads(int staff, const Item& item, double top)
    {
        const Event& event = *item.event;
        const NoteValue value = event.duration.value;
        const char32_t head = value == NoteValue::Whole ? wholeHead : value == NoteValue::Half ? halfHead : blackHead;
        const double width = headWidth(value);
        const double shift = (item.stemUp ? 1 : -1) * (width - stemWidth);
        const Instrument& instrument = m_score.staves[staff]->instrument;
        double rightEdge = item.x + width;
        std::set<double> dotRows;
        for (size_t i = item.pitches.size(); i-- > 0;) {
            const double y = yOf(item, item.pitches[i]);
            const double x = item.x + (item.displaced[i] ? shift : 0);
            rightEdge = std::max(rightEdge, x + width);
            const Tone tone = instrument.canPlay(event.notes[i].pitch()) ? item.voice : warningTone;
            m_out.glyphs.push_back({head, {x, top + y}, event.id, 1, tone});
            for (double ledger = -1; ledger >= y; --ledger)
                line({x - 0.4, top + ledger}, {x + width + 0.4, top + ledger}, 0.16);
            for (double ledger = 5; ledger <= y; ++ledger)
                line({x - 0.4, top + ledger}, {x + width + 0.4, top + ledger}, 0.16);
            if (item.accidentals[i]) {
                m_out.glyphs.push_back({accidentalSymbol(*item.accidentals[i]),
                                        {item.x - item.shift - item.accidentalPlaces[i], top + y}, event.id, 1, tone});
            }
            // Dots sit in the spaces, never on a line.
            const bool onLine = std::floor(y) == y;
            dotRows.insert(onLine ? y - 0.5 : y);
        }
        for (double y : dotRows) {
            for (int i = 0; i < event.duration.dots; ++i)
                m_out.glyphs.push_back({dotSymbol, {rightEdge + 0.45 + 0.7 * i, top + y}, event.id, 1, item.voice});
        }
    }

    // The stem's x, and the heights of the outer notes.
    struct StemBase {
        double x;
        double nearEnd; // the note that the stem starts from
        double farNote; // the note closest to the stem's tip
    };

    StemBase stemBase(int staff, const Item& item, double top) const
    {
        const double low = top + lowestY(staff, item);
        const double high = top + highestY(staff, item);
        if (item.stemUp)
            return {item.x + headWidth(item.event->duration.value) - stemWidth / 2, low - 0.17, high};
        return {item.x + stemWidth / 2, high + 0.17, low};
    }

    void placeStem(int staff, Item& item, double top)
    {
        const NoteValue value = item.event->duration.value;
        if (item.event->isRest())
            return;
        item.tip = top + (item.stemUp ? highestY(staff, item) - 0.5 : lowestY(staff, item) + 0.5);
        if (value == NoteValue::Whole)
            return;
        const StemBase base = stemBase(staff, item, top);
        const double extra = std::max(0, flagCount(value) - 2) * 0.75 + tremoloRoom(item);
        const double middle = top + 2;
        const double tip = item.stemUp ? std::min(base.farNote - stemLength - extra, middle)
                                       : std::max(base.farNote + stemLength + extra, middle);
        item.tip = tip;
        m_out.lines.push_back({{base.x, base.nearEnd}, {base.x, tip}, stemWidth, item.voice});
        if (const int flags = flagCount(value)) {
            const char32_t symbol = (item.stemUp ? flagUp8th : flagDown8th) + char32_t(2 * (flags - 1));
            m_out.glyphs.push_back({symbol, {base.x - stemWidth / 2, tip}, item.event->id, 1, item.voice});
        }
    }

    void placeBeamed(int staff, std::vector<Item>& items, size_t first, size_t end, double top)
    {
        const bool up = items[first].stemUp;
        const double direction = up ? -1 : 1;
        std::vector<StemBase> stems;
        int mostFlags = 0;
        double strokes = 0;
        for (size_t i = first; i < end; ++i) {
            stems.push_back(stemBase(staff, items[i], top));
            mostFlags = std::max(mostFlags, flagCount(items[i].event->duration.value));
            strokes = std::max(strokes, tremoloRoom(items[i]));
        }
        const double span = stems.back().x - stems.front().x;
        const double rise = std::clamp((stems.back().farNote - stems.front().farNote) / 2, -1.0, 1.0);
        const double slope = rise / span;
        const double length = stemLength - 0.25 + std::max(0, mostFlags - 2) * beamStep + strokes;
        // Move the beam out until every stem is long enough and reaches the middle line.
        double offset = up ? 1e9 : -1e9;
        for (const StemBase& stem : stems) {
            const double onSlope = slope * (stem.x - stems.front().x);
            const double tip = up ? std::min(stem.farNote - length, top + 2) : std::max(stem.farNote + length, top + 2);
            offset = up ? std::min(offset, tip - onSlope) : std::max(offset, tip - onSlope);
        }
        const auto beamY = [&](double x) { return offset + slope * (x - stems.front().x); };
        const Tone tone = items[first].voice;
        for (size_t i = first; i < end; ++i) {
            const StemBase& stem = stems[i - first];
            items[i].tip = beamY(stem.x);
            m_out.lines.push_back({{stem.x, stem.nearEnd}, {stem.x, beamY(stem.x)}, stemWidth, tone});
        }

        const auto flags = [&](size_t i) { return flagCount(items[first + i].event->duration.value); };
        for (int level = 0; level < mostFlags; ++level) {
            const double shift = -direction * level * beamStep + -direction * beamThickness / 2;
            const auto beam = [&](double from, double to) {
                m_out.beams.push_back({{from - stemWidth / 2, beamY(from) + shift},
                                       {to + stemWidth / 2, beamY(to) + shift}, beamThickness, tone});
            };
            for (size_t i = 0; i < stems.size(); ++i) {
                if (flags(i) <= level)
                    continue;
                size_t last = i;
                while (last + 1 < stems.size() && flags(last + 1) > level)
                    ++last;
                if (last > i)
                    beam(stems[i].x, stems[last].x);
                else if (i > 0) // a lone short note gets a stub toward its neighbour
                    beam(stems[i].x - 1.1, stems[i].x);
                else
                    beam(stems[i].x, stems[i].x + 1.1);
                i = last;
            }
        }
    }

    // One voice of the whole score, for what goes from note to note.
    struct Placed {
        const Item* item;
        int bar;
        bool shared; // with other voices in its bar
        bool followsGap; // the bar before it has nothing in this voice
    };

    std::vector<Placed> musicOf(int staff, int voice) const
    {
        std::vector<Placed> out;
        int last = -1;
        for (int bar = 0; bar < m_score.barCount(); ++bar) {
            const BarPlan& plan = m_plans[bar][staff];
            const std::vector<Item>* items = plan.items(voice);
            for (size_t i = 0; items && i < items->size(); ++i) {
                out.push_back({&(*items)[i], bar, plan.shared(), i == 0 && last < bar - 1});
                last = bar;
            }
        }
        return out;
    }

    double topOf(int staff, int bar) const { return m_out.systems[m_out.systemOf(bar)].staffTops[staff]; }

    void placeTies(int staff, const std::vector<Placed>& music)
    {
        for (size_t i = 0; i + 1 < music.size(); ++i) {
            if (!music[i + 1].followsGap)
                placeTiesBetween(staff, music[i], music[i + 1]);
        }
    }

    void placeTiesBetween(int staff, const Placed& from, const Placed& to)
    {
        const Item& item = *from.item;
        const auto& notes = item.event->notes;
        const int system = m_out.systemOf(from.bar);
        const int nextSystem = m_out.systemOf(to.bar);
        for (size_t i = 0; i < notes.size(); ++i) {
            if (!notes[i].tiedToNext)
                continue;
            // Ties curve away from the stem; in chords the lower half curves down.
            const bool up = from.shared ? item.stemUp : notes.size() == 1 ? !item.stemUp : i >= (notes.size() + 1) / 2;
            const double height = yOf(item, item.pitches[i]) + (up ? -0.7 : 0.7);
            const auto y = [&](int s) { return m_out.systems[s].staffTops[staff] + height; };
            const double left = item.x + headWidth(item.event->duration.value) * 0.75 + item.event->duration.dots * 0.9;
            const double right = to.item->x + 0.3;
            if (system == nextSystem) {
                m_out.ties.push_back({{left, y(system)}, {right, y(system)}, up, 0, item.voice});
            } else {
                m_out.ties.push_back({{left, y(system)}, {m_out.barEnd[from.bar] - 0.3, y(system)}, up, 0, item.voice});
                m_out.ties.push_back({{m_out.barStart[to.bar] - 0.8, y(nextSystem)}, {right, y(nextSystem)}, up, 0, item.voice});
            }
        }
    }

    void placeSlurs(int staff, const std::vector<Placed>& music)
    {
        std::optional<size_t> start;
        for (size_t i = 0; i < music.size(); ++i) {
            if (music[i].item->event->slurEnd && start) {
                placeSlur(staff, {music.begin() + int64_t(*start), music.begin() + int64_t(i) + 1});
                start.reset();
            }
            if (music[i].item->event->slurStart)
                start = i;
        }
    }

    void placeSlur(int staff, const std::vector<Placed>& notes)
    {
        const Item& first = *notes.front().item;
        const bool allUp = std::ranges::all_of(notes, [](const Placed& p) { return p.item->event->isRest() || p.item->stemUp; });
        const bool above = slurIsAbove(first, notes.front().shared, allUp);
        const double away = above ? -0.6 : 0.6;
        // One arc for each system.
        for (size_t i = 0; i < notes.size();) {
            const int system = m_out.systemOf(notes[i].bar);
            size_t end = i;
            while (end < notes.size() && m_out.systemOf(notes[end].bar) == system)
                ++end;
            const auto point = [&](const Placed& p) {
                return Point{p.item->x + headWidth(p.item->event->duration.value) / 2,
                             edgeOf(staff, *p.item, topOf(staff, p.bar), above) + away};
            };
            Point from = point(notes[i]);
            Point to = point(notes[end - 1]);
            if (i > 0)
                from.x = m_out.barStart[m_out.systems[system].firstBar] - 0.8;
            if (end < notes.size())
                to.x = m_out.barEnd[m_out.systems[system].lastBar] - 0.3;
            const double width = std::max(1.0, to.x - from.x);
            double height = std::clamp(width * 0.12, 0.8, 2.2);
            for (size_t k = i; k < end; ++k) {
                const Point p = point(notes[k]);
                const double t = (p.x - from.x) / width;
                if (t < 0.03 || t > 0.97)
                    continue;
                const double base = from.y + (to.y - from.y) * t;
                height = std::max(height, (above ? base - p.y : p.y - base) / (3 * t * (1 - t)));
            }
            m_out.ties.push_back({from, to, above, std::min(height, 9.0), first.voice});
            i = end;
        }
    }

    // A line from each note to the next one.
    void placeGlissandos(int staff, const std::vector<Placed>& music)
    {
        for (size_t i = 0; i + 1 < music.size(); ++i) {
            const Item& item = *music[i].item;
            const Item& next = *music[i + 1].item;
            if (!(item.event->articulations & Glissando) || next.event->isRest() || music[i + 1].followsGap)
                continue;
            const int system = m_out.systemOf(music[i].bar);
            const int nextSystem = m_out.systemOf(music[i + 1].bar);
            double wide = 0; // the next note's accidentals
            for (size_t n = 0; n < next.accidentals.size(); ++n)
                wide = std::max(wide, next.accidentals[n] ? next.accidentalPlaces[n] : 0);
            const double left = item.x + headWidth(item.event->duration.value) + item.event->duration.dots * 0.9 + 0.3;
            const double right = next.x - wide - 0.3;
            // Chords with as many notes slide from each note to its own.
            const size_t count = item.pitches.size() == next.pitches.size() ? item.pitches.size() : 1;
            for (size_t n = 0; n < count; ++n) {
                const double from = yOf(item, item.pitches[item.pitches.size() - 1 - n]);
                const double to = yOf(next, next.pitches[next.pitches.size() - 1 - n]);
                const auto y = [&](int s, double height) { return m_out.systems[size_t(s)].staffTops[size_t(staff)] + height; };
                double end = right;
                if (system == nextSystem) {
                    line({left, y(system, from)}, {right, y(system, to)}, 0.16);
                } else {
                    end = m_out.barEnd[music[i].bar] - 0.3;
                    line({left, y(system, from)}, {end, y(system, (from + to) / 2)}, 0.16);
                    line({m_out.barStart[music[i + 1].bar] - 0.8, y(nextSystem, (from + to) / 2)}, {right, y(nextSystem, to)}, 0.16);
                }
                if (n == 0) {
                    const Point middle{(left + end) / 2, y(system, system == nextSystem ? (from + to) / 2 : (3 * from + to) / 4)};
                    m_out.marks.push_back({{MarkRef::Sign, staff, item.voice, {music[i].bar, item.start}, Glissando}, system, item.x, middle.y, middle.y,
                                           middle.x - 0.8, middle.y - 0.6, middle.x + 0.8, middle.y + 0.6});
                }
            }
        }
    }

    void placeLyrics(int staff, const std::vector<Placed>& music, int verse)
    {
        const auto baseline = [&](const Placed& p) {
            return m_out.systems[size_t(m_out.systemOf(p.bar))].lines[size_t(staff)].lyrics[size_t(p.item->voice)] + verse * lyricsUnderLyrics;
        };
        const Placed* before = nullptr;
        double textEnd = 0;
        for (const Placed& p : music) {
            const std::string lyric = p.item->event->lyricOf(verse);
            if (lyric.empty())
                continue;
            const double head = headWidth(p.item->event->duration.value);
            const bool sameSystem = before && m_out.systemOf(before->bar) == m_out.systemOf(p.bar);
            if (lyric == "_") {
                const double from = sameSystem ? textEnd + 0.3 : m_out.barStart[p.bar];
                if (before && p.item->x + head > from)
                    line({from, baseline(p)}, {p.item->x + head, baseline(p)}, thinLineWidth);
                textEnd = std::max(textEnd, p.item->x + head - 0.3);
                continue;
            }
            const bool goesOn = lyric.size() > 1 && lyric.back() == '-';
            const std::string text = goesOn ? lyric.substr(0, lyric.size() - 1) : lyric;
            const double middle = p.item->x + head / 2;
            const double half = textWidth(text, lyricSize) / 2;
            if (before && before->item->event->lyricOf(verse).back() == '-') {
                const double right = sameSystem ? middle - half : m_out.barEnd[m_out.systems[m_out.systemOf(before->bar)].lastBar];
                m_out.labels.push_back({"-", {(textEnd + right) / 2, baseline(*before)}, Label::Center, lyricSize});
            }
            const double y = baseline(p) - p.item->event->lyricLift * liftStep;
            m_out.labels.push_back({text, {middle, y}, Label::Center, lyricSize});
            m_out.marks.push_back({{MarkRef::Lyric, staff, p.item->voice, {p.bar, p.item->start}, unsigned(verse)}, m_out.systemOf(p.bar), p.item->x, y, baseline(p),
                                   middle - half, y - 1.5, middle + half, y + 0.5});
            textEnd = middle + half;
            before = &p;
        }
    }

    void glyph(char32_t symbol, Point at) { m_out.glyphs.push_back({symbol, at}); }
    void line(Point from, Point to, double width) { m_out.lines.push_back({from, to, width}); }

    const Score& m_score;
    const PageFormat* m_format; // nullptr for the screen
    double m_margin;
    std::vector<int> m_joined; // how many bars are drawn as one here; 0 for the ones after the first
    bool m_braces = false;     // on paper, later lines leave room for braces
    std::vector<std::vector<Column>> m_columns; // per bar
    std::vector<std::vector<BarPlan>> m_plans;  // per bar, per staff
    std::vector<std::vector<Reach>> m_reaches;  // per system, per staff
    std::vector<Span> m_spans;
    // What a staff has anywhere, because that decides the standard heights for the whole score.
    struct Kinds {
        bool chords = false;
        bool dynamics = false;
        std::array<int, maxVoices> verses = {}; // by voice
    };
    std::vector<Kinds> m_kinds; // per staff
    std::vector<Clef> m_lastClefs;             // per staff, at the end of the bars that are planned
    std::vector<std::vector<Clef>> m_barClefs; // per staff, per bar, at its start
    std::map<std::pair<Id, bool>, double> m_edges; // how far signs on a note reach, above (true) or below
    Layout m_out;
};

} // namespace

const Slot* Layout::slotAt(int staff, Moment at, int voice) const
{
    const auto after = std::ranges::upper_bound(slots, std::tuple(staff, voice, at), {}, [](const Slot& s) {
        return std::tuple(s.staff, s.voice, s.at);
    });
    if (after == slots.begin() || std::prev(after)->staff != staff || std::prev(after)->voice != voice)
        return nullptr;
    return &*std::prev(after);
}

std::optional<Layout::Hit> Layout::hitTest(Point p, std::optional<int> voice) const
{
    // How far a point is outside a stretch from `from` to `to`.
    const auto outside = [](double v, double from, double to) { return std::max({from - v, v - to, 0.0}); };
    constexpr double reach = 7; // room for notes on ledger lines
    int system = -1;
    Hit hit;
    double nearest = reach;
    double top = 0;
    for (int s = 0; s < int(systems.size()); ++s) {
        for (int staff = 0; staff < int(systems[s].staffTops.size()); ++staff) {
            const double y = systems[s].staffTops[staff];
            const double away = outside(p.y, y, y + 4);
            if (away < nearest) {
                nearest = away;
                system = s;
                hit.staff = staff;
                top = y;
            }
        }
    }
    if (system < 0)
        return std::nullopt;
    const System& s = systems[system];
    if (outside(p.x, barStart[s.firstBar] - 8, barEnd[s.lastBar] + 3) > 0)
        return std::nullopt;
    int bar = s.firstBar;
    while (bar < s.lastBar && p.x >= barEnd[bar])
        ++bar;
    // A note far outside its staff can be nearer to another one.
    if (!voice) {
        for (const Slot& slot : slots) {
            if (slot.system == systemOf(bar) && slot.at.bar == bar && p.x > slot.x - 0.5 && p.x < slot.x + 1.7
                && p.y > slot.top + slot.highest - 0.6 && p.y < slot.top + slot.lowest + 0.6
                && (slot.highest < 0 || slot.lowest > staffHeight)) {
                hit.staff = slot.staff;
                top = slot.top;
            }
        }
    }
    hit.at = {bar, 0};
    hit.voice = voice.value_or(0);
    double bestX = 1e9;
    double bestY = 1e9;
    for (int v = 0; v < maxVoices; ++v) {
        if (voice && *voice != v)
            continue;
        const Slot* found = slotAt(hit.staff, {bar, 0}, v);
        if (!found || found->at.bar != bar)
            continue;
        // Between two notes, the nearer one; a little to the right, because `x` is a note's left edge.
        for (const Slot* next = found + 1; next < slots.data() + slots.size(); ++next) {
            if (next->staff != hit.staff || next->voice != v || next->at.bar != bar
                || p.x < std::max(next->x - 0.8, (next[-1].x + next->x) / 2 + 0.4))
                break;
            found = next;
        }
        // Of several voices, the one that is nearest from left to right, and then up or down.
        const double awayX = outside(p.x, found->x - 0.8, found->x + 2);
        const double awayY = outside(p.y - top, found->highest, found->lowest);
        if (awayX < bestX - 0.5 || (awayX < bestX + 0.5 && awayY < bestY)) {
            bestX = awayX;
            bestY = awayY;
            hit.at = found->at;
            hit.voice = v;
        }
    }
    hit.fromMiddle = int(std::lround((top + 2 - p.y) * 2));
    // The inverse of xAt, which never runs backwards.
    double low = 0;
    double high = 1;
    for (int i = 0; i < 24; ++i) {
        const double middle = (low + high) / 2;
        (xAt(bar, middle * barLength[bar]) <= p.x - 0.6 ? low : high) = middle;
    }
    hit.time = low * barLength[bar];
    return hit;
}

int Layout::systemOf(int bar) const
{
    for (int i = 0; i < int(systems.size()); ++i) {
        if (bar <= systems[i].lastBar)
            return i;
    }
    return int(systems.size()) - 1;
}

double Layout::xAt(Moment at) const
{
    if (at.bar >= int(barStart.size()))
        return barEnd.empty() ? 0 : barEnd.back();
    return xAt(at.bar, at.offset.toDouble());
}

double Layout::xAt(int bar, double target) const
{
    // The nearest known columns on either side, from any staff. A centred whole-bar rest is not one.
    double fromTime = 0;
    double fromX = musicStart[bar] + 1.2;
    double toTime = barLength[bar];
    double toX = barEnd[bar];
    for (const Slot& slot : slots) {
        if (slot.at.bar != bar)
            continue;
        const double time = slot.at.offset.toDouble();
        if (time <= target && time > fromTime) {
            fromTime = time;
            fromX = slot.x;
        }
        if (time > target && time < toTime) {
            toTime = time;
            toX = slot.x;
        }
    }
    return fromX + (toX - fromX) * std::clamp((target - fromTime) / (toTime - fromTime), 0.0, 1.0);
}

Layout layoutScore(const Score& score, double width)
{
    return Engraver(score, width).run();
}

Layout layoutPages(const Score& score, const PageFormat& format)
{
    return Engraver(score, format.width, &format).run();
}

const PlacedMark* Layout::placedMark(const MarkRef& ref) const
{
    const auto found = std::ranges::find_if(marks, [&](const PlacedMark& m) { return m.ref == ref && !m.continued; });
    return found == marks.end() ? nullptr : &*found;
}

TextPlace Layout::textPlace(const MarkRef& ref) const
{
    const PlacedMark* placed = placedMark(ref);
    const System& system = systems[size_t(systemOf(ref.at.bar))];
    const System::Lines& lines = system.lines[size_t(ref.staff)];
    const Slot* slot = ref.kind == MarkRef::Lyric || ref.kind == MarkRef::Fingering ? slotAt(ref.staff, ref.at, ref.voice) : nullptr;
    const double x = slot ? slot->x : xAt(ref.at);
    TextPlace out;
    switch (ref.kind) {
    case MarkRef::Lyric: out = {{x + 0.65, lines.lyrics[size_t(ref.voice)] + ref.sign * verseDistance}, Label::Center, lyricSize}; break;
    case MarkRef::Chord: out = {{x, lines.chords}, Label::Left, chordSize}; break;
    case MarkRef::Fingering:
        out = {{x + 0.65, system.staffTops[size_t(ref.staff)] - 0.6 + std::min(0.0, slot ? slot->highest - 0.5 : 0.0)}, Label::Center, 1.7};
        break;
    case MarkRef::Tempo:
    case MarkRef::BarText:
        out = {{barStart[size_t(ref.at.bar)] + (ref.at.bar > system.firstBar ? 0.5 : 0), system.tempo}, Label::Left, ref.kind == MarkRef::Tempo ? tempoSize : textSize, ref.kind == MarkRef::Tempo};
        break;
    default: out = {{x, lines.texts}, Label::Left, textSize}; break;
    }
    if (placed) {
        out.at.y = placed->y;
        if (out.align == Label::Left)
            out.at.x = placed->left;
        else
            out.at.x = (placed->left + placed->right) / 2;
    }
    return out;
}

const PlacedMark* Layout::markAt(Point p) const
{
    const PlacedMark* best = nullptr;
    double nearest = 0.4; // small signs are hard to hit
    for (const PlacedMark& mark : marks) {
        const double away = std::max({mark.left - p.x, p.x - mark.right, mark.top - p.y, p.y - mark.bottom, 0.0});
        if (away < nearest) {
            nearest = away;
            best = &mark;
        }
    }
    return best;
}

Layout::Landing Layout::landing(const Score& score, const PlacedMark& mark, Point from, Point to) const
{
    const MarkRef& ref = mark.ref;
    const double x = mark.x + to.x - from.x;
    const double y = mark.y + to.y - from.y;
    // The standard height on each line of music. A sign has it from its note.
    const auto lineOf = [&](int s) {
        const System& system = systems[size_t(s)];
        if (s == mark.system)
            return mark.standard;
        switch (ref.kind) {
        case MarkRef::Tempo:
        case MarkRef::BarText:
        case MarkRef::Rehearsal: return system.tempo;
        case MarkRef::Text: return system.lines[size_t(ref.staff)].texts;
        case MarkRef::Pedal: return system.lines[size_t(ref.staff)].pedal;
        case MarkRef::Ottava:
            return mark.standard < systems[size_t(mark.system)].staffTops[size_t(ref.staff)] ? system.lines[size_t(ref.staff)].ottavaAbove
                                                                                            : system.lines[size_t(ref.staff)].ottavaBelow;
        case MarkRef::Chord: return system.lines[size_t(ref.staff)].chords;
        case MarkRef::Lyric: return system.lines[size_t(ref.staff)].lyrics[size_t(ref.voice)] + ref.sign * verseDistance;
        case MarkRef::Fingering:
        case MarkRef::Sign: return system.staffTops[size_t(ref.staff)] + mark.standard - systems[size_t(mark.system)].staffTops[size_t(ref.staff)];
        case MarkRef::Hairpin: return system.lines[size_t(ref.staff)].dynamics - 0.6;
        case MarkRef::Dynamic: break;
        }
        return system.lines[size_t(ref.staff)].dynamics;
    };
    int system = mark.system;
    Moment place = ref.at;
    // The part of a crescendo on a later line only goes up and down.
    if (!mark.continued) {
        for (int s = 0; s < int(systems.size()); ++s) {
            if (std::abs(y - lineOf(s)) < std::abs(y - lineOf(system)))
                system = s;
        }
        double nearest = system == mark.system ? std::abs(mark.x - x) : 1e9;
        const auto offer = [&](Moment at, double atX) {
            if (std::abs(atX - x) < nearest && canMoveMark(score, ref, at)) {
                nearest = std::abs(atX - x);
                place = at;
            }
        };
        if (ref.forEverybody()) {
            for (int bar = systems[size_t(system)].firstBar; bar <= systems[size_t(system)].lastBar; ++bar)
                offer({bar, 0}, barStart[size_t(bar)]);
        } else {
            for (const Slot& slot : slots) {
                const bool ownVoice = ref.kind == MarkRef::Lyric || ref.kind == MarkRef::Sign || ref.kind == MarkRef::Fingering;
                if (slot.system == system && slot.staff == ref.staff && (!ownVoice || slot.voice == ref.voice))
                    offer(slot.at, slot.x);
            }
        }
    }
    if (!ref.hasHeight() || ((ref.kind == MarkRef::Sign || ref.kind == MarkRef::Fingering) && place != ref.at))
        return {place, 0};
    const double up = lineOf(system) - y;
    const int lift = std::abs(up) < snapDistance ? 0 : std::clamp(int(std::lround(up / liftStep)), -mostLift, mostLift);
    return {place, lift};
}

} // namespace toccata
