#include "layout/layout.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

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

// An event with what the engraver needs to know about it.
struct Item {
    const Event* event = nullptr;
    Fraction start;
    std::vector<std::optional<int>> accidentals; // one per note; empty if none is printed
    bool stemUp = true;
    double x = 0;
    int beamGroup = -1;
};

// One bar of one staff, ready to place.
struct BarPlan {
    std::vector<Item> items; // empty for a whole-bar rest
};

// All staves of one bar share one set of columns.
struct Column {
    Fraction start;
    double before = 0; // room for accidentals
    double space = 0;
    double x = 0;
};

class Engraver {
public:
    Engraver(const Score& score, double width) : m_score(score)
    {
        m_out.width = width;
        m_out.barStart.resize(score.barCount());
        m_out.barEnd.resize(score.barCount());
        m_out.musicStart.resize(score.barCount());
        for (const BarInfo& info : score.barInfo)
            m_out.barLength.push_back(info.length().toDouble());
    }

    Layout run()
    {
        for (int bar = 0; bar < m_score.barCount(); ++bar)
            planBar(bar);
        breakIntoSystems();
        placeTies();
        std::ranges::sort(m_out.slots, [](const Slot& a, const Slot& b) {
            return a.staff != b.staff ? a.staff < b.staff : a.at < b.at;
        });
        return std::move(m_out);
    }

private:
    double noteY(int staff, const Note& note) const
    {
        const Instrument& instrument = m_score.staves[staff]->instrument;
        return (middleLine(instrument.clef) - instrument.staffPosition(note.pitch())) * 0.5 + 2;
    }

    void planBar(int bar)
    {
        std::map<Fraction, Column> columns;
        columns[0].start = 0;
        std::vector<BarPlan> plans;
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            BarPlan plan;
            std::map<int, int> inForce;
            // Only the first voice is drawn until voices arrive.
            Fraction t;
            for (const Event& event : m_score.bar(staff, bar).voices[0].events) {
                Item item{&event, t, {}, true, 0, -1};
                double accidentals = 0;
                for (const Note& note : event.notes) {
                    const Pitch& p = note.pitch();
                    const auto known = inForce.find(p.diatonic());
                    const int expected =
                        known != inForce.end() ? known->second : keyAlter(m_score.barInfo[bar].fifths, p.step);
                    const bool print = p.alter != expected && !(t == Fraction(0) && continuesTie(staff, bar, p));
                    item.accidentals.push_back(print ? std::optional(p.alter) : std::nullopt);
                    if (print)
                        accidentals += accidentalWidth(p.alter) + 0.2;
                    if (print || known != inForce.end())
                        inForce[p.diatonic()] = p.alter;
                }
                item.stemUp = stemGoesUp(staff, {&event});
                Column& column = columns[t];
                column.start = t;
                column.before = std::max(column.before, accidentals);
                plan.items.push_back(std::move(item));
                t += event.duration.length();
            }
            groupBeams(staff, bar, plan);
            plans.push_back(std::move(plan));
        }
        std::vector<Column> list;
        for (auto& [start, column] : columns)
            list.push_back(column);
        const Fraction length = m_score.barInfo[bar].length();
        for (size_t i = 0; i < list.size(); ++i)
            list[i].space = naturalSpace((i + 1 < list.size() ? list[i + 1].start : length) - list[i].start);
        m_columns.push_back(std::move(list));
        m_plans.push_back(std::move(plans));
    }

    bool continuesTie(int staff, int bar, const Pitch& pitch) const
    {
        if (bar == 0 || m_score.bar(staff, bar - 1).voices[0].events.empty())
            return false;
        const Event& last = m_score.bar(staff, bar - 1).voices[0].events.back();
        return std::ranges::any_of(last.notes,
                                   [&](const Note& n) { return n.tiedToNext && n.pitch() == pitch; });
    }

    // The note farthest from the middle line decides; on a draw the stem goes down.
    bool stemGoesUp(int staff, const std::vector<const Event*>& events) const
    {
        double highest = 1e9;
        double lowest = -1e9;
        for (const Event* event : events) {
            for (const Note& note : event->notes) {
                highest = std::min(highest, noteY(staff, note));
                lowest = std::max(lowest, noteY(staff, note));
            }
        }
        return lowest - 2 > 2 - highest;
    }

    // Beams join flagged notes within one beat. In 6/8 that is a dotted quarter.
    void groupBeams(int staff, int bar, BarPlan& plan)
    {
        const std::vector<Fraction> beats = m_score.barInfo[bar].beatStarts();
        int group = 0;
        for (size_t i = 0; i < plan.items.size();) {
            size_t end = i;
            const auto beatOf = [&](const Item& item) {
                return std::ranges::upper_bound(beats, item.start) - beats.begin();
            };
            const auto beamable = [](const Item& item) {
                return !item.event->isRest() && flagCount(item.event->duration.value) > 0;
            };
            while (end < plan.items.size() && beamable(plan.items[end])
                   && beatOf(plan.items[end]) == beatOf(plan.items[i]))
                ++end;
            if (end - i >= 2) {
                std::vector<const Event*> events;
                for (size_t k = i; k < end; ++k)
                    events.push_back(plan.items[k].event);
                const bool up = stemGoesUp(staff, events);
                for (size_t k = i; k < end; ++k) {
                    plan.items[k].beamGroup = group;
                    plan.items[k].stemUp = up;
                }
                ++group;
            }
            i = std::max(end, i + 1);
        }
    }

    bool keyChanges(int bar) const { return bar > 0 && m_score.barInfo[bar].fifths != m_score.barInfo[bar - 1].fifths; }
    bool timeChanges(int bar) const { return bar > 0 && !m_score.barInfo[bar].sameTime(m_score.barInfo[bar - 1]); }

    // Room for the signatures at the start of a bar. The first bar of a system always shows the key.
    double signatureWidth(int bar, bool startsSystem) const
    {
        const BarInfo& info = m_score.barInfo[bar];
        double width = 0;
        if (startsSystem || keyChanges(bar))
            width += keyWidth(info.fifths);
        if (keyChanges(bar) && info.fifths == 0)
            width += std::abs(m_score.barInfo[bar - 1].fifths) * accidentalWidth(0) + 0.6;
        if (bar == 0 || timeChanges(bar))
            width += timeWidth(info);
        return width > 0 && !startsSystem ? width + 0.8 : width;
    }

    void placeSignatures(int bar, bool startsSystem, double x, const std::vector<double>& tops)
    {
        const BarInfo& info = m_score.barInfo[bar];
        if (!startsSystem)
            x += 0.8;
        // Heights above the middle line in the treble clef, in the order that they are written.
        static constexpr int sharps[] = {4, 1, 5, 2, -1, 3, 0};
        static constexpr int flats[] = {0, 3, -1, 2, -2, 1, -3};
        const auto accidentals = [&](int fifths, int alter) {
            for (int i = 0; i < std::abs(fifths); ++i) {
                for (int staff = 0; staff < m_score.staffCount(); ++staff) {
                    const Clef clef = m_score.staves[staff]->instrument.clef;
                    const int lower = clef == Clef::Alto ? 1 : clef == Clef::Bass ? 2 : 0;
                    const int height = (fifths > 0 ? sharps : flats)[i] - lower;
                    glyph(accidentalSymbol(alter), {x, tops[staff] + 2 - height * 0.5});
                }
                x += accidentalWidth(alter);
            }
            if (fifths != 0)
                x += 0.6;
        };
        if (keyChanges(bar) && info.fifths == 0)
            accidentals(m_score.barInfo[bar - 1].fifths, 0);
        if (startsSystem || keyChanges(bar))
            accidentals(info.fifths, info.fifths > 0 ? 1 : -1);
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

    double naturalWidth(int bar) const
    {
        double width = 1.2;
        for (const Column& c : m_columns[bar])
            width += c.before + c.space;
        return std::max(width, 7.0);
    }

    double labelWidth() const
    {
        size_t longest = 0;
        for (const StaffPtr& staff : m_score.staves)
            longest = std::max(longest, staff->instrument.name.size());
        const bool braces = std::ranges::any_of(m_score.staves, [](const StaffPtr& s) { return s->instrument.twoStaves; });
        return 1.0 * double(longest) + (braces ? 2.2 : 1);
    }

    void breakIntoSystems()
    {
        double top = topMargin;
        if (!m_score.title.empty())
            m_out.labels.push_back({m_score.title, {m_out.width / 2, top - 0.5}, Label::Center, 4});
        if (!m_score.composer.empty())
            m_out.labels.push_back({m_score.composer, {m_out.width - pageMargin, top + 2}, Label::Right, 2.1});
        if (!m_score.title.empty() || !m_score.composer.empty())
            top += 6;
        const double right = m_out.width - pageMargin;
        for (int first = 0; first < m_score.barCount();) {
            const bool isFirst = first == 0;
            const double left = pageMargin + (isFirst ? labelWidth() : 0);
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
                natural += naturalWidth(last++);
            }
            // Fill the line, but leave a short last line short.
            double stretch = (room - signatures) / natural;
            if (last == m_score.barCount() || stretch < 1)
                stretch = std::min(stretch, 1.35);
            placeSystem(first, last, left, musicStart, stretch, top);
            const System& placed = m_out.systems.back();
            top = std::max(placed.bottom + systemDistance, placed.lowest + clearance + 3);
            first = last;
        }
        m_out.height = m_out.systems.empty()
            ? 0
            : std::max(m_out.systems.back().bottom + topMargin, m_out.systems.back().lowest + clearance);
    }

    // How far notes and stems reach above and below a staff.
    struct Reach {
        double above = 0;
        double below = 0;
    };

    Reach reachOf(int staff, int first, int last) const
    {
        Reach reach;
        for (int bar = first; bar < last; ++bar) {
            for (const Item& item : m_plans[bar][staff].items) {
                for (const Note& note : item.event->notes) {
                    const double y = noteY(staff, note);
                    const double stem = stemLength + 1;
                    reach.above = std::max(reach.above, -(y - (item.stemUp ? stem : 1)));
                    reach.below = std::max(reach.below, y + (item.stemUp ? 1 : stem) - staffHeight);
                }
            }
        }
        return reach;
    }

    void placeSystem(int first, int last, double left, double musicStart, double stretch, double top)
    {
        const int staves = m_score.staffCount();
        std::vector<double> tops;
        Reach previous;
        for (int staff = 0; staff < staves; ++staff) {
            const Reach reach = reachOf(staff, first, last);
            if (staff == 0) {
                // `top` already leaves the usual margin above the staff.
                // The first system has the tempo above it.
                top += std::max(0.0, reach.above + clearance + (first == 0 ? 2.5 : 0) - topMargin);
                tops.push_back(top);
            } else {
                tops.push_back(tops.back() + staffHeight
                               + std::max(staffDistance, previous.below + reach.above + clearance));
            }
            previous = reach;
        }
        const auto staffTop = [&](int staff) { return tops[staff]; };
        const double bottom = tops.back() + staffHeight;
        const int system = int(m_out.systems.size());
        m_out.systems.push_back(
            {first, last - 1, top, bottom, top - reachOf(0, first, last).above, bottom + previous.below, tops});

        double x = musicStart;
        for (int bar = first; bar < last; ++bar) {
            m_out.barStart[bar] = x;
            if (bar > first) {
                placeSignatures(bar, false, x, tops);
                x += signatureWidth(bar, false);
            }
            m_out.musicStart[bar] = x;
            const double barWidth = naturalWidth(bar) * stretch;
            double at = x + 1.2;
            double fixed = 1.2;
            double flexible = 0;
            for (const Column& c : m_columns[bar]) {
                fixed += c.before;
                flexible += c.space;
            }
            const double scale = (barWidth - fixed) / flexible;
            for (Column& c : m_columns[bar]) {
                at += c.before;
                c.x = at;
                at += c.space * scale;
            }
            x += barWidth;
            m_out.barEnd[bar] = x;
            for (int staff = 0; staff < staves; ++staff)
                placeBar(staff, bar, system, staffTop(staff));
            const bool final = bar == m_score.barCount() - 1;
            if (final) {
                line({x - 0.25, top}, {x - 0.25, bottom}, 0.5);
                line({x - 0.95, top}, {x - 0.95, bottom}, 0.16);
            } else {
                line({x, top}, {x, bottom}, 0.16);
            }
        }

        if (staves > 1)
            line({left, top}, {left, bottom}, 0.16);
        if (first > 0)
            m_out.labels.push_back({std::to_string(first + 1), {left, top - 2.2}, Label::Left, 1.8});
        placeSignatures(first, true, left + 4, tops);
        if (first == 0) {
            const double y = std::min(top - 2.6, m_out.systems.back().highest - 1);
            glyph(tempoQuarter, {left, y});
            m_out.labels.push_back({"= " + std::to_string(int(std::lround(m_score.quartersPerMinute))),
                                    {left + 1.8, y}, Label::Left, 1.9});
        }
        for (int staff = 0; staff < staves; ++staff) {
            const double y = staffTop(staff);
            for (int i = 0; i < 5; ++i)
                line({left, y + i}, {x, y + i}, 0.13);
            const Instrument& instrument = m_score.staves[staff]->instrument;
            const auto [symbol, clefLine] = clefSymbol(instrument.clef);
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
                m_out.glyphs.push_back({brace, {left - 0.3 - 0.28 * scale, partBottom}, 0, scale});
            }
            if (first == 0) {
                m_out.labels.push_back({instrument.name, {left - (lastOfPart > staff ? 2.2 : 1), (y + partBottom) / 2 + 0.7},
                                        Label::Right, 2.1});
            }
        }
    }

    void placeBar(int staff, int bar, int system, double top)
    {
        BarPlan& plan = m_plans[bar][staff];
        const double barEnd = m_out.barEnd[bar];
        if (plan.items.empty()) {
            const double x = (m_out.musicStart[bar] + barEnd) / 2 - 0.56;
            glyph(wholeRest, {x, top + 1});
            m_out.slots.push_back({staff, {bar, 0}, system, x, barEnd, top});
            return;
        }
        for (Item& item : plan.items) {
            const auto column = std::ranges::find(m_columns[bar], item.start, &Column::start);
            item.x = column->x;
        }
        for (size_t i = 0; i < plan.items.size(); ++i) {
            const Item& item = plan.items[i];
            const double end = i + 1 < plan.items.size() ? plan.items[i + 1].x : barEnd;
            m_out.slots.push_back({staff, {bar, item.start}, system, item.x, end, top});
            if (item.event->isRest())
                placeRest(item, top);
            else
                placeHeads(staff, item, top);
        }
        for (size_t i = 0; i < plan.items.size();) {
            size_t end = i + 1;
            const int group = plan.items[i].beamGroup;
            while (group >= 0 && end < plan.items.size() && plan.items[end].beamGroup == group)
                ++end;
            if (group >= 0)
                placeBeamed(staff, plan, i, end, top);
            else
                placeStem(staff, plan.items[i], top);
            i = end;
        }
    }

    void placeRest(const Item& item, double top)
    {
        const NoteValue value = item.event->duration.value;
        glyph(wholeRest + char32_t(value), {item.x, top + (value == NoteValue::Whole ? 1 : 2)}, item.event->id);
        for (int i = 0; i < item.event->duration.dots; ++i)
            glyph(dotSymbol, {item.x + 1.6 + 0.7 * i, top + 1.5}, item.event->id);
    }

    void placeHeads(int staff, const Item& item, double top)
    {
        const Event& event = *item.event;
        const NoteValue value = event.duration.value;
        const char32_t head = value == NoteValue::Whole ? wholeHead : value == NoteValue::Half ? halfHead : blackHead;
        const double width = headWidth(value);

        // Neighbouring notes cannot share one side of the stem.
        std::vector<bool> displaced(event.notes.size(), false);
        const auto collides = [&](size_t a, size_t b) {
            return std::abs(event.notes[a].pitch().diatonic() - event.notes[b].pitch().diatonic()) <= 1;
        };
        if (item.stemUp) {
            for (size_t i = 1; i < event.notes.size(); ++i)
                displaced[i] = collides(i, i - 1) && !displaced[i - 1];
        } else {
            for (size_t i = event.notes.size() - 1; i-- > 0;)
                displaced[i] = collides(i, i + 1) && !displaced[i + 1];
        }
        const double shift = (item.stemUp ? 1 : -1) * (width - stemWidth);
        double leftEdge = item.x;
        double rightEdge = item.x + width;
        for (size_t i = 0; i < event.notes.size(); ++i) {
            const double x = item.x + (displaced[i] ? shift : 0);
            leftEdge = std::min(leftEdge, x);
            rightEdge = std::max(rightEdge, x + width);
        }
        double accidentalX = leftEdge - 0.2;
        std::set<double> dotRows;
        for (size_t i = event.notes.size(); i-- > 0;) {
            const double y = noteY(staff, event.notes[i]);
            const double x = item.x + (displaced[i] ? shift : 0);
            glyph(head, {x, top + y}, event.id);
            for (double ledger = -1; ledger >= y; --ledger)
                line({x - 0.4, top + ledger}, {x + width + 0.4, top + ledger}, 0.16);
            for (double ledger = 5; ledger <= y; ++ledger)
                line({x - 0.4, top + ledger}, {x + width + 0.4, top + ledger}, 0.16);
            if (item.accidentals[i]) {
                accidentalX -= accidentalWidth(*item.accidentals[i]);
                glyph(accidentalSymbol(*item.accidentals[i]), {accidentalX, top + y}, event.id);
                accidentalX -= 0.2;
            }
            // Dots sit in the spaces, never on a line.
            const bool onLine = std::floor(y) == y;
            dotRows.insert(onLine ? y - 0.5 : y);
        }
        for (double y : dotRows) {
            for (int i = 0; i < event.duration.dots; ++i)
                glyph(dotSymbol, {rightEdge + 0.45 + 0.7 * i, top + y}, event.id);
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
        const double low = top + noteY(staff, item.event->notes.front());
        const double high = top + noteY(staff, item.event->notes.back());
        if (item.stemUp)
            return {item.x + headWidth(item.event->duration.value) - stemWidth / 2, low - 0.17, high};
        return {item.x + stemWidth / 2, high + 0.17, low};
    }

    void placeStem(int staff, const Item& item, double top)
    {
        const NoteValue value = item.event->duration.value;
        if (item.event->isRest() || value == NoteValue::Whole)
            return;
        const StemBase base = stemBase(staff, item, top);
        const double extra = std::max(0, flagCount(value) - 2) * 0.75;
        const double middle = top + 2;
        const double tip = item.stemUp ? std::min(base.farNote - stemLength - extra, middle)
                                       : std::max(base.farNote + stemLength + extra, middle);
        line({base.x, base.nearEnd}, {base.x, tip}, stemWidth);
        if (const int flags = flagCount(value)) {
            const char32_t symbol = (item.stemUp ? flagUp8th : flagDown8th) + char32_t(2 * (flags - 1));
            glyph(symbol, {base.x - stemWidth / 2, tip}, item.event->id);
        }
    }

    void placeBeamed(int staff, const BarPlan& plan, size_t first, size_t end, double top)
    {
        const bool up = plan.items[first].stemUp;
        const double direction = up ? -1 : 1;
        std::vector<StemBase> stems;
        int mostFlags = 0;
        for (size_t i = first; i < end; ++i) {
            stems.push_back(stemBase(staff, plan.items[i], top));
            mostFlags = std::max(mostFlags, flagCount(plan.items[i].event->duration.value));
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
        for (const StemBase& stem : stems)
            line({stem.x, stem.nearEnd}, {stem.x, beamY(stem.x)}, stemWidth);

        const auto flags = [&](size_t i) { return flagCount(plan.items[first + i].event->duration.value); };
        for (int level = 0; level < mostFlags; ++level) {
            const double shift = -direction * level * beamStep + -direction * beamThickness / 2;
            const auto beam = [&](double from, double to) {
                m_out.beams.push_back({{from - stemWidth / 2, beamY(from) + shift},
                                       {to + stemWidth / 2, beamY(to) + shift}, beamThickness});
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

    void placeTies()
    {
        for (int staff = 0; staff < m_score.staffCount(); ++staff) {
            for (int bar = 0; bar < m_score.barCount(); ++bar) {
                const BarPlan& plan = m_plans[bar][staff];
                for (size_t i = 0; i < plan.items.size(); ++i) {
                    const Item* next = nullptr;
                    int nextBar = bar;
                    if (i + 1 < plan.items.size()) {
                        next = &plan.items[i + 1];
                    } else if (bar + 1 < m_score.barCount() && !m_plans[bar + 1][staff].items.empty()) {
                        next = &m_plans[bar + 1][staff].items.front();
                        nextBar = bar + 1;
                    }
                    if (next)
                        placeTiesBetween(staff, plan.items[i], bar, *next, nextBar);
                }
            }
        }
    }

    void placeTiesBetween(int staff, const Item& item, int bar, const Item& next, int nextBar)
    {
        const auto& notes = item.event->notes;
        const int system = m_out.systemOf(bar);
        const int nextSystem = m_out.systemOf(nextBar);
        for (size_t i = 0; i < notes.size(); ++i) {
            if (!notes[i].tiedToNext)
                continue;
            // Ties curve away from the stem; in chords the lower half curves down.
            const bool up = notes.size() == 1 ? !item.stemUp : i >= (notes.size() + 1) / 2;
            const auto y = [&](int s) {
                return m_out.systems[s].staffTops[staff] + noteY(staff, notes[i])
                    + (up ? -0.7 : 0.7);
            };
            const double from = item.x + headWidth(item.event->duration.value) * 0.75 + item.event->duration.dots * 0.9;
            const double to = next.x + 0.3;
            if (system == nextSystem) {
                m_out.ties.push_back({{from, y(system)}, {to, y(system)}, up});
            } else {
                m_out.ties.push_back({{from, y(system)}, {m_out.barEnd[bar] - 0.3, y(system)}, up});
                m_out.ties.push_back({{m_out.barStart[nextBar] - 0.8, y(nextSystem)}, {to, y(nextSystem)}, up});
            }
        }
    }

    void glyph(char32_t symbol, Point at, Id event = 0) { m_out.glyphs.push_back({symbol, at, event, 1}); }
    void line(Point from, Point to, double width) { m_out.lines.push_back({from, to, width}); }

    const Score& m_score;
    std::vector<std::vector<Column>> m_columns; // per bar
    std::vector<std::vector<BarPlan>> m_plans;  // per bar, per staff
    Layout m_out;
};

} // namespace

const Slot* Layout::slotAt(int staff, Moment at) const
{
    const auto after = std::ranges::upper_bound(slots, std::pair(staff, at), {}, [](const Slot& s) {
        return std::pair(s.staff, s.at);
    });
    if (after == slots.begin() || std::prev(after)->staff != staff)
        return nullptr;
    return &*std::prev(after);
}

std::optional<Layout::Hit> Layout::hitTest(Point p) const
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
    // Between two notes, the nearer one; a little to the right, because `x` is a note's left edge.
    const Slot* found = slotAt(hit.staff, {bar, 0});
    for (const Slot* next = found + 1; next < slots.data() + slots.size(); ++next) {
        if (next->staff != hit.staff || next->at.bar != bar || p.x < std::max(next->x - 0.8, (next[-1].x + next->x) / 2 + 0.4))
            break;
        found = next;
    }
    hit.at = found->at;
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

} // namespace toccata
