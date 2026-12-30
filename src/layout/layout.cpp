#include "layout/layout.h"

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

// SMuFL code points and the glyph sizes of Bravura, in staff spaces.
constexpr char32_t brace = 0xE000, gClef = 0xE050, gClef8Below = 0xE052, cClef = 0xE05C, fClef = 0xE062;
constexpr char32_t timeDigit0 = 0xE080, dotSymbol = 0xE1E7, tempoQuarter = 0xECA5;
constexpr char32_t wholeHead = 0xE0A2, halfHead = 0xE0A3, blackHead = 0xE0A4;
constexpr char32_t flagUp8th = 0xE240, flagDown8th = 0xE241; // shorter flags follow in pairs
constexpr char32_t flatSign = 0xE260, naturalSign = 0xE261, sharpSign = 0xE262, doubleSharp = 0xE263,
                   doubleFlat = 0xE264;
constexpr char32_t wholeRest = 0xE4E3; // shorter rests follow in order
constexpr char32_t tupletThree = 0xE883;
// Above a note; the symbol for below follows it.
constexpr std::pair<Articulation, char32_t> articulationSymbols[] = {
    {Staccato, 0xE4A2}, {Tenuto, 0xE4A4}, {Accent, 0xE4A0}, {Marcato, 0xE4AC}, {Fermata, 0xE4C0}};
struct OrnamentSymbol {
    Articulation ornament;
    char32_t symbol;
    double width, above, below; // the baseline
};
constexpr OrnamentSymbol ornamentSymbols[] = {{Trill, 0xE566, 2.08, 1.56, 0}, {Turn, 0xE567, 1.84, 0.87, 0},
    {InvertedTurn, 0xE568, 1.84, 0.87, 0}, {ShortTrill, 0xE56C, 2.9, 0.98, 0}, {Mordent, 0xE56D, 2.92, 1.28, 0.29}};
constexpr char32_t segnoSign = 0xE047, codaSign = 0xE048;

char32_t dynamicSymbol(const std::string& text)
{
    static const std::map<std::string, char32_t> symbols = {{"ppp", 0xE52A}, {"pp", 0xE52B}, {"p", 0xE520}, {"mp", 0xE52C},
        {"mf", 0xE52D}, {"f", 0xE522}, {"ff", 0xE52F}, {"fff", 0xE530}, {"sfz", 0xE539}};
    const auto found = symbols.find(text);
    return found == symbols.end() ? 0 : found->second;
}

constexpr double staffHeight = 4;
constexpr double stemWidth = 0.12;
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

// Roughly; the exact width depends on the system's font.
double textWidth(const std::string& text, double size)
{
    const auto letters = std::ranges::count_if(text, [](char c) { return (c & 0xC0) != 0x80; });
    return double(letters) * size * 0.6;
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

double headWidth(NoteValue value) { return value == NoteValue::Whole ? 1.688 : 1.18; }

double accidentalWidth(int alter)
{
    switch (alter) {
    case -2: return 1.65;
    case -1: return 0.9;
    case 0: return 0.67;
    default: return 1.0;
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

double numberWidth(int n)
{
    double width = 0;
    for (; n > 0; n /= 10)
        width += n % 10 == 1 ? 1.336 : 1.736;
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
    bool slurred = false;          // needs room for a slur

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

struct Hairpin {
    int staff;
    Moment start;
    Moment end;
    bool louder;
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
        for (int staff = 0; staff < score.staffCount(); ++staff) {
            for (int bar = 0; bar < score.barCount(); ++bar) {
                for (const Mark& mark : score.bar(staff, bar).marks) {
                    if (mark.isHairpin()) {
                        const Moment start{bar, mark.at};
                        m_hairpins.push_back({staff, start, advance(score, start, mark.length), mark.kind == Mark::Crescendo});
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
                placeLyrics(staff, music);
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
                    item.middle = music.clefs.empty() && t > Fraction(0) ? v.items.back().middle : middleAt(t);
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
                        item.shift += 1.3 + (std::ranges::any_of(items[0]->displaced, std::identity{}) ? 1 : 0);
                }
                shift = std::max(shift, item.shift);
                if (!item.stemUp && std::ranges::any_of(item.displaced, std::identity{}))
                    left = std::max(left, headWidth(item.event->duration.value) - stemWidth - item.shift);
            }
            for (Item* item : items) {
                for (GraceItem& grace : item->graces) {
                    for (const Pitch& p : grace.pitches) {
                        const auto known = inForce.find(p.diatonic());
                        const bool print = p.alter != (known != inForce.end() ? known->second : keyAlter(fifths, p.step));
                        grace.accidentals.push_back(print ? std::optional(p.alter) : std::nullopt);
                        if (print)
                            inForce[p.diatonic()] = p.alter;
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
                    const auto known = inForce.find(p.diatonic());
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
                        now[p.diatonic()] = p.alter;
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
            for (const VoicePlan& v : plans[size_t(staff)].voices) {
                const Item* before = nullptr;
                for (const Item& item : v.items) {
                    const std::string& lyric = item.event->lyric;
                    if (lyric.empty() || lyric == "_")
                        continue;
                    const double half = textWidth(lyric, lyricSize) / 2;
                    if (before) {
                        require(indexOf(before->start), indexOf(item.start),
                                textWidth(before->event->lyric, lyricSize) / 2 + half + 0.9);
                    } else if (half > 1.2) {
                        Column& column = columns[indexOf(item.start)];
                        column.before = std::max(column.before, half - 1.2);
                    }
                    before = &item;
                }
                if (before)
                    require(indexOf(before->start), columns.size(), textWidth(before->event->lyric, lyricSize) / 2 + 1);
            }
        }
    }

    std::string writtenChord(int staff, int bar, const std::string& chord) const
    {
        const Pitch middleC;
        const Pitch written = m_score.written(staff, bar, middleC);
        return chordText(transposeChord(chord, written.diatonic() - middleC.diatonic(), written.midi() - middleC.midi()));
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

    // The bars that need room for a slur.
    void findSlurs()
    {
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            for (int voice = 0; voice < maxVoices; ++voice) {
                bool open = false;
                for (int bar = 0; bar < m_score.barCount(); ++bar) {
                    BarPlan& plan = m_plans[bar][staff];
                    plan.slurred = plan.slurred || open;
                    const std::vector<Item>* items = plan.items(voice);
                    for (size_t i = 0; items && i < items->size(); ++i) {
                        const Event& event = *(*items)[i].event;
                        plan.slurred = plan.slurred || event.slurStart || event.slurEnd;
                        open = (open && !event.slurEnd) || event.slurStart;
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
                right -= numberWidth(n % 10 == 0 ? 2 : n % 10); // a zero is as wide as a two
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
                if (!rests || !music.marks.empty() || (!music.clefs.empty() && music.clefs.back().at > Fraction(0)) || m_plans[bar][staff].slurred)
                    return false;
            }
            return std::ranges::none_of(m_hairpins, [&](const Hairpin& h) {
                return h.start < Moment{bar + 1, 0} && h.end > Moment{bar, 0};
            });
        };
        const auto startsAnew = [&](int bar) {
            const BarInfo& info = m_score.barInfo[bar];
            const BarInfo& before = m_score.barInfo[bar - 1];
            return keyChanges(bar) || timeChanges(bar) || clefChanges(bar) || info.tempo > 0 || info.rehearsal || info.repeatStart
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
        return std::max(width, m_score.barInfo[bar].shorter > Fraction(0) ? 4.5 : 7.0);
    }

    // A part has its name at the top of the page instead.
    bool hasLabels() const { return !m_format || m_format->part.empty(); }

    double labelWidth() const
    {
        if (!hasLabels())
            return m_braces ? 1.5 : 0;
        size_t longest = 0;
        for (const StaffPtr& staff : m_score.staves)
            longest = std::max(longest, size_t(std::ranges::count_if(staff->instrument.name, [](char c) { return (c & 0xC0) != 0x80; })));
        const bool braces = std::ranges::any_of(m_score.staves, [](const StaffPtr& s) { return s->instrument.twoStaves; });
        return 1.0 * double(longest) + (braces ? 2.2 : 1);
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
            if (!m_score.title.empty())
                m_out.labels.push_back({m_score.title, {m_out.width / 2, 4}, Label::Center, 4.5});
            if (!m_format->part.empty())
                m_out.labels.push_back({m_format->part, {0, 7}, Label::Left, 2.4});
            if (!m_score.composer.empty())
                m_out.labels.push_back({m_score.composer, {m_out.width, 7}, Label::Right, 2.4});
            top = !m_format->part.empty() || !m_score.composer.empty() ? 10 : !m_score.title.empty() ? 7 : 0;
            placeOnPages(top);
            return;
        }
        if (!m_score.title.empty())
            m_out.labels.push_back({m_score.title, {m_out.width / 2, top - 0.5}, Label::Center, 4});
        if (!m_score.composer.empty())
            m_out.labels.push_back({m_score.composer, {m_out.width - pageMargin, top + 2}, Label::Right, 2.1});
        if (!m_score.title.empty() || !m_score.composer.empty())
            top += 6;
        for (const Break& line : breakLines()) {
            const Extent extent = measure(line.first, line.last);
            // `top` already leaves the usual margin above the staff.
            top += std::max(0.0, extent.reaches[0].above + clearance + (extent.tempoLine ? 2.5 : 0) - topMargin);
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
            const double music = std::max(extents[i].reaches[0].above, i > 0 ? 3.8 : 0.0);
            return extents[i].tempoLine ? std::max(music + 1, 2.6) + 3 : music + 0.5;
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

    // How far everything reaches above and below a staff, and the lines on which words and signs stand.
    struct Reach {
        double above = 0;
        double below = 0;
        double chords = 0;   // baselines, counted from the top line
        double dynamics = 0;
        std::map<int, double> lyrics = {}; // by voice
    };

    Reach reachOf(int staff, int first, int last) const
    {
        Reach reach;
        bool chords = false;
        bool dynamics = false;
        std::set<int> sung;
        for (int bar = first; bar < last; ++bar) {
            const BarPlan& plan = m_plans[bar][staff];
            if (const int joined = m_joined[size_t(bar)]; joined != 1) {
                reach.above = std::max(reach.above, joined ? 3.0 : 0.0);
                continue;
            }
            double above = 0;
            double below = 0;
            for (const VoicePlan& v : plan.voices) {
                for (const Item& item : v.items) {
                    // Triplet numbers go at the stems; most other signs at the heads.
                    double moreAbove = item.event->triplet && item.stemUp ? 2 : 0;
                    double moreBelow = item.event->triplet && !item.stemUp ? 2 : 0;
                    for (const auto& [articulation, symbol] : articulationSymbols) {
                        if (!(item.event->articulations & articulation))
                            continue;
                        const double size = articulation == Fermata ? 2 : 1.2;
                        (articulationAbove(articulation, item, plan.shared()) ? moreAbove : moreBelow) += size;
                    }
                    for (const OrnamentSymbol& o : ornamentSymbols) {
                        if (item.event->articulations & o.ornament)
                            (articulationAbove(o.ornament, item, plan.shared()) ? moreAbove : moreBelow) += o.above + o.below + 0.6;
                    }
                    for (const GraceItem& grace : item.graces) {
                        const bool up = graceStemsUp(item, plan.shared());
                        above = std::max(above, -(yOf(item, grace.pitches.back()) - (up ? graceStem + 0.4 : 0.8)));
                        below = std::max(below, yOf(item, grace.pitches.front()) + (up ? 1.4 : graceStem + 0.4) - staffHeight);
                    }
                    if (item.event->isRest()) {
                        above = std::max(above, item.event->triplet && item.stemUp ? 2.0 : 0);
                        below = std::max(below, item.event->triplet && !item.stemUp ? 2.0 : 0);
                        continue;
                    }
                    const double stem = stemLength + 0.4;
                    above = std::max(above, -(highestY(staff, item) - (item.stemUp ? stem : 1)) + moreAbove);
                    below = std::max(below, lowestY(staff, item) + (item.stemUp ? 1 : stem) - staffHeight + moreBelow);
                    if (!item.event->lyric.empty())
                        sung.insert(v.voice);
                }
            }
            reach.above = std::max(reach.above, above + (plan.slurred ? 1.5 : 0));
            reach.below = std::max(reach.below, below + (plan.slurred ? 1.5 : 0));
            for (const Mark& mark : m_score.bar(staff, bar).marks)
                (mark.kind == Mark::Chord ? chords : dynamics) = true;
        }
        for (const Hairpin& h : m_hairpins)
            dynamics = dynamics || (h.staff == staff && h.start.bar < last && h.end > Moment{first, 0});
        if (chords) {
            reach.chords = -std::max(reach.above + 0.6, 1.5);
            reach.above = -reach.chords + 1.8;
        }
        if (dynamics) {
            reach.dynamics = staffHeight + reach.below + 2.2;
            reach.below = reach.dynamics - staffHeight + 0.7;
        }
        for (int voice : sung) {
            reach.lyrics[voice] = staffHeight + std::max(reach.below, 1.0) + 1.9;
            reach.below = reach.lyrics[voice] - staffHeight + 0.6;
        }
        return reach;
    }

    // Whether anything stands above the first staff that is for all of them.
    bool hasTempoLine(int first, int last) const
    {
        for (int bar = first; bar < last; ++bar) {
            if (m_score.barInfo[bar].tempo > 0 || m_score.barInfo[bar].rehearsal)
                return true;
        }
        return false;
    }

    // How high a line of music is, before it has a place.
    struct Extent {
        std::vector<Reach> reaches;
        std::vector<double> offsets; // of each staff's top line from the first one
        bool tempoLine;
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
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            Reach reach = reachOf(staff, first, last);
            if (staff == 0) {
                // Endings, and above them signs such as D.C. al Fine, stand between the music and the tempo.
                bool endings = false;
                bool signs = false;
                for (int bar = first; bar < last; ++bar) {
                    endings = endings || m_score.barInfo[bar].endings;
                    signs = signs || m_score.barInfo[bar].signs & unsigned(Segno | Coda) || !wordsAfter(bar).empty();
                }
                if (endings) {
                    out.endings = -std::max(reach.above, 1.0) - 0.6;
                    reach.above = -out.endings + 2.4;
                }
                if (signs) {
                    out.signs = -std::max(reach.above, 1.0) - 0.8;
                    reach.above = -out.signs + 2.4;
                }
            }
            out.offsets.push_back(staff == 0 ? 0
                                             : out.offsets.back() + staffHeight
                    + std::max(staffDistance, out.reaches.back().below + reach.above + clearance));
            out.reaches.push_back(reach);
        }
        return out;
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
            {first, last - 1, top, bottom, top - reaches[0].above, bottom + reaches.back().below, tops});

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
                line({x - 0.25, top}, {x - 0.25, bottom}, 0.5);
                line({x - 0.95, top}, {x - 0.95, bottom}, 0.16);
            } else {
                line({x, top}, {x, bottom}, 0.16);
            }
        }

        if (staves > 1)
            line({left, top}, {left, bottom}, 0.16);
        if (first > 0)
            m_out.labels.push_back({std::to_string(m_score.barNumber(first)), {left, top - 2.2}, Label::Left, 1.8});
        placeSignatures(first, true, left + 4, tops);
        placeEndings(first, last, top + extent.endings);
        placeSigns(first, last, top + extent.signs);
        if (tempoLine) {
            const double y = std::min(top - 2.6, m_out.systems.back().highest - 1);
            for (int bar = first; bar < last; ++bar)
                placeTempo(bar, bar == 0 ? left : m_out.barStart[bar] + (bar == first ? 0 : 0.5), y);
            m_out.systems.back().highest = y - 2;
        }
        for (int staff = 0; staff < staves; ++staff) {
            const double y = staffTop(staff);
            for (int i = 0; i < 5; ++i)
                line({left, y + i}, {x, y + i}, 0.13);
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
                m_out.glyphs.push_back({brace, {left - 0.3 - 0.28 * scale, partBottom}, 0, scale, 0});
            }
            if (first == 0 && hasLabels()) {
                m_out.labels.push_back({instrument.name, {left - (lastOfPart > staff ? 2.2 : 1), (y + partBottom) / 2 + 0.7},
                                        Label::Right, 2.1});
            }
        }
    }

    // A thick and a thin line and dots, to the right of `x` for a start and to the left of it for an end.
    void placeRepeat(double x, bool start, const std::vector<double>& tops)
    {
        const double side = start ? 1 : -1;
        const double bottom = tops.back() + staffHeight;
        line({x + side * 0.25, tops[0]}, {x + side * 0.25, bottom}, 0.5);
        line({x + side * 0.85, tops[0]}, {x + side * 0.85, bottom}, 0.16);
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
            line({left, y - 2}, {right, y - 2}, 0.16);
            if (bar == from) {
                line({left, y - 2.08}, {left, y}, 0.16);
                m_out.labels.push_back({endingsText(info.endings) + ".", {left + 0.6, y - 0.1}, Label::Left, 1.8});
            }
            if (end == to && m_score.barInfo[to - 1].repeatEnd)
                line({right, y - 2.08}, {right, y}, 0.16);
            bar = end;
        }
    }

    void placeSigns(int first, int last, double y)
    {
        for (int bar = first; bar < last; ++bar) {
            double x = m_out.barStart[bar] - 0.8;
            for (const auto& [sign, symbol, scale, below] : {std::tuple(Segno, segnoSign, 0.75, 0.0), std::tuple(Coda, codaSign, 0.6, 0.35)}) {
                if (!(m_score.barInfo[bar].signs & sign))
                    continue;
                m_out.glyphs.push_back({symbol, {x, y - below}, 0, scale, 0});
                x += 3;
            }
            const bool signNext = bar + 1 < last && m_score.barInfo[bar + 1].signs & unsigned(Segno | Coda);
            double right = m_out.barEnd[bar] - (signNext ? 1.5 : 0);
            const std::vector<std::string> words = wordsAfter(bar);
            for (size_t i = words.size(); i-- > 0;) {
                m_out.labels.push_back({words[i], {right, y}, Label::Right, 1.9});
                right -= textWidth(words[i], 1.9) + 1;
            }
        }
    }

    void placeTempo(int bar, double x, double y)
    {
        const BarInfo& info = m_score.barInfo[bar];
        const std::string mark = m_score.rehearsalMark(bar);
        const std::string speed = "= " + std::to_string(int(std::lround(info.tempo)));
        // In a narrow last bar it starts earlier, so that it stays on the page.
        const double wanted = (mark.empty() ? 0 : textWidth(mark, 2.4) + 2.2)
            + (info.tempo <= 0 ? 0 : (info.tempoText.empty() ? 0 : textWidth(info.tempoText, 2.1) + 1) + 1.8 + textWidth(speed, 1.9));
        x = std::max(m_margin, std::min(x, m_out.width - m_margin - wanted));
        if (!mark.empty()) {
            const double width = textWidth(mark, 2.4) + 1.2;
            m_out.labels.push_back({mark, {x + width / 2, y}, Label::Center, 2.4});
            line({x, y + 0.6}, {x + width, y + 0.6}, 0.16);
            line({x, y - 2.2}, {x + width, y - 2.2}, 0.16);
            line({x, y - 2.28}, {x, y + 0.68}, 0.16);
            line({x + width, y - 2.28}, {x + width, y + 0.68}, 0.16);
            x += width + 1;
        }
        if (info.tempo <= 0)
            return;
        if (!info.tempoText.empty()) {
            m_out.labels.push_back({info.tempoText, {x, y}, Label::Left, 2.1});
            x += textWidth(info.tempoText, 2.1) + 1;
        }
        glyph(tempoQuarter, {x, y});
        m_out.labels.push_back({speed, {x + 1.8, y}, Label::Left, 1.9});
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

    void placeMarks(int staff, int bar, double top)
    {
        const Reach& reach = m_reaches.back()[staff];
        for (const Mark& mark : m_score.bar(staff, bar).marks) {
            const double x = columnX(bar, mark.at);
            if (mark.kind == Mark::Chord) {
                m_out.labels.push_back({writtenChord(staff, bar, mark.text), {x, top + reach.chords}, Label::Left, chordSize});
            } else if (mark.kind == Mark::Dynamic) {
                if (const char32_t symbol = dynamicSymbol(mark.text))
                    glyph(symbol, {x - 0.3, top + reach.dynamics});
                else
                    m_out.labels.push_back({mark.text, {x, top + reach.dynamics}, Label::Left, 2});
            }
        }
        // The part of each hairpin that is in this bar.
        for (const Hairpin& h : m_hairpins) {
            const Moment barEnd{bar + 1, 0};
            const Moment from = std::max(h.start, Moment{bar, 0});
            const Moment to = std::min(h.end, barEnd);
            if (h.staff != staff || from >= to)
                continue;
            const auto open = [&](Moment at) {
                const double part = (distance(m_score, h.start, at) / distance(m_score, h.start, h.end)).toDouble();
                return 0.65 * (h.louder ? part : 1 - part);
            };
            const auto hasDynamic = [&](Moment at) {
                return at.bar < m_score.barCount() && std::ranges::any_of(m_score.bar(staff, at.bar).marks, [&](const Mark& m) {
                    return m.kind == Mark::Dynamic && m.at == at.offset;
                });
            };
            const double left = from == h.start ? columnX(bar, from.offset) + (hasDynamic(from) ? 2.6 : 0) : m_out.barStart[bar];
            const double right = to == barEnd ? musicEnd(bar) - (to == h.end ? 0.8 : 0) : columnX(bar, to.offset) - 0.8;
            const double y = top + reach.dynamics - 0.6;
            if (right <= left)
                continue;
            line({left, y - open(from)}, {right, y - open(to)}, 0.16);
            line({left, y + open(from)}, {right, y + open(to)}, 0.16);
        }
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
            x += numberWidth(digit == '0' ? 2 : digit - '0');
        }
    }

    void placeBar(int staff, int bar, int system, double top)
    {
        BarPlan& plan = m_plans[bar][staff];
        const double barEnd = musicEnd(bar);
        placeMarks(staff, bar, top);
        for (const BarPlan::SmallClef& clef : plan.clefs)
            placeSmallClef(clef.clef, std::ranges::find(m_columns[bar], clef.at, &Column::start)->x - clef.place, top);
        if (!plan.items(0)) {
            const double x = (m_out.musicStart[bar] + barEnd) / 2 - 0.56;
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
            placeArticulations(staff, item, top, shared);
            placeGraces(item, column(item), top, shared);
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
        if (beamed) {
            m_out.glyphs.push_back({tupletThree, {middle - 0.6, y + (above ? 0 : 1.4)}, 0, 1, tone});
        } else {
            const double hook = above ? 0.8 : -0.8;
            y += above ? -0.5 : 0.5;
            m_out.lines.push_back({{left, y + hook}, {left, y}, 0.13, tone});
            m_out.lines.push_back({{left, y}, {middle - 1, y}, 0.13, tone});
            m_out.lines.push_back({{middle + 1, y}, {right, y}, 0.13, tone});
            m_out.lines.push_back({{right, y}, {right, y + hook}, 0.13, tone});
            m_out.glyphs.push_back({tupletThree, {middle - 0.6, y + 0.7}, 0, 1, tone});
        }
        // A slur over it has to go around.
        for (size_t i = first; i < end; ++i)
            m_edges[{items[i].event->id, above}] = y + (above ? -0.8 : 0.8);
    }

    static bool articulationAbove(Articulation articulation, const Item& item, bool shared)
    {
        if (shared)
            return item.stemUp;
        return articulation == Marcato || articulation == Fermata || articulation & ornaments || !item.stemUp;
    }

    void placeArticulations(int staff, const Item& item, double top, bool shared)
    {
        const double middle = item.x + headWidth(item.event->duration.value) / 2;
        for (const auto& [articulation, symbol] : articulationSymbols) {
            if (!(item.event->articulations & articulation))
                continue;
            if (articulation == Fermata)
                placeOrnament(staff, item, top, shared);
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
            const double half = articulation == Staccato ? 0.17 : articulation == Tenuto ? 0.06 : articulation == Accent ? 0.45 : 0;
            const double width = articulation == Staccato ? 0.34 : articulation == Marcato ? 0.94 : articulation == Fermata ? 2.42 : 1.35;
            m_out.glyphs.push_back({symbol + (above ? 0 : 1), {middle - width / 2, y + (above ? half : -half)}, item.event->id, 1, item.voice});
            const double height = articulation == Fermata ? 1.4 : articulation == Marcato ? 1.1 : half;
            m_edges[{item.event->id, above}] = y + (above ? -height : height);
        }
        if (!(item.event->articulations & Fermata))
            placeOrnament(staff, item, top, shared);
    }

    // Outside the staff, and closer to the note than a fermata.
    void placeOrnament(int staff, const Item& item, double top, bool shared)
    {
        for (const OrnamentSymbol& o : ornamentSymbols) {
            if (!(item.event->articulations & o.ornament))
                continue;
            const bool above = articulationAbove(o.ornament, item, shared);
            const double edge = edgeOf(staff, item, top, above);
            const double y = above ? std::min(edge, top) - 0.5 - o.below : std::max(edge, top + staffHeight) + 0.5 + o.above;
            const double middle = item.x + headWidth(item.event->duration.value) / 2;
            m_out.glyphs.push_back({o.symbol, {middle - o.width / 2, y}, item.event->id, 1, item.voice});
            m_edges[{item.event->id, above}] = above ? y - o.above : y + o.below;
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
            m_out.glyphs.push_back({dotSymbol, {item.x + 1.6 + 0.7 * i, top + aside + 1.5}, item.event->id, 1, item.voice});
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
        const double extra = std::max(0, flagCount(value) - 2) * 0.75;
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
        for (size_t i = first; i < end; ++i) {
            stems.push_back(stemBase(staff, items[i], top));
            mostFlags = std::max(mostFlags, flagCount(items[i].event->duration.value));
        }
        const double span = stems.back().x - stems.front().x;
        const double rise = std::clamp((stems.back().farNote - stems.front().farNote) / 2, -1.0, 1.0);
        const double slope = rise / span;
        const double length = stemLength - 0.25 + std::max(0, mostFlags - 2) * beamStep;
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
        // On the side of the heads if all stems go the same way, and above if not.
        const bool allUp = std::ranges::all_of(notes, [](const Placed& p) { return p.item->event->isRest() || p.item->stemUp; });
        const bool above = notes.front().shared ? first.stemUp : !allUp;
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

    void placeLyrics(int staff, const std::vector<Placed>& music)
    {
        const auto baseline = [&](const Placed& p) {
            const int system = m_out.systemOf(p.bar);
            const auto& lines = m_reaches[size_t(system)][size_t(staff)].lyrics;
            const auto found = lines.find(p.item->voice);
            return m_out.systems[system].staffTops[staff] + (found == lines.end() ? 8 : found->second);
        };
        const Placed* before = nullptr;
        double textEnd = 0;
        for (const Placed& p : music) {
            const std::string& lyric = p.item->event->lyric;
            if (lyric.empty())
                continue;
            const double head = headWidth(p.item->event->duration.value);
            const bool sameSystem = before && m_out.systemOf(before->bar) == m_out.systemOf(p.bar);
            if (lyric == "_") {
                const double from = sameSystem ? textEnd + 0.3 : m_out.barStart[p.bar];
                if (before && p.item->x + head > from)
                    line({from, baseline(p)}, {p.item->x + head, baseline(p)}, 0.13);
                textEnd = std::max(textEnd, p.item->x + head - 0.3);
                continue;
            }
            const bool goesOn = lyric.size() > 1 && lyric.back() == '-';
            const std::string text = goesOn ? lyric.substr(0, lyric.size() - 1) : lyric;
            const double middle = p.item->x + head / 2;
            const double half = textWidth(text, lyricSize) / 2;
            if (before && before->item->event->lyric.back() == '-') {
                const double right = sameSystem ? middle - half : m_out.barEnd[m_out.systems[m_out.systemOf(before->bar)].lastBar];
                m_out.labels.push_back({"-", {(textEnd + right) / 2, baseline(*before)}, Label::Center, lyricSize});
            }
            m_out.labels.push_back({text, {middle, baseline(p)}, Label::Center, lyricSize});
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
    std::vector<Hairpin> m_hairpins;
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

} // namespace toccata
