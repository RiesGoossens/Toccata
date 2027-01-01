#include "commands/commands.h"

#include "model/edit.h"
#include "model/instruments.h"
#include "model/marks.h"
#include "model/notation.h"
#include "model/repeats.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdlib>
#include <functional>
#include <iterator>

namespace toccata {
namespace {

std::string lower(std::string s)
{
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return s;
}

std::string plural(int n, const std::string& one, const std::string& many = "")
{
    return std::to_string(n) + " " + (n == 1 ? one : many.empty() ? one + "s" : many);
}

std::string noNote(const Editor& e)
{
    const Event* event = e.currentEvent();
    return event && !event->isRest() ? "" : "There is no note here.";
}

std::string noNoteOrSelection(const Editor& e)
{
    return e.doc.selection ? "" : noNote(e);
}

std::optional<Duration> durationArg(const Args& args)
{
    static const std::map<std::string, NoteValue> values = {
        {"whole", NoteValue::Whole},   {"half", NoteValue::Half},           {"quarter", NoteValue::Quarter},
        {"eighth", NoteValue::Eighth}, {"sixteenth", NoteValue::Sixteenth}, {"thirtysecond", NoteValue::ThirtySecond}};
    const auto it = values.find(args.text("value"));
    if (it == values.end())
        return std::nullopt;
    return Duration{it->second, 0};
}

std::optional<int> stepArg(const Args& args)
{
    const std::string name = args.text("step");
    const size_t step = name.size() == 1 ? std::string_view("CDEFGAB").find(name[0]) : std::string_view::npos;
    if (step == std::string_view::npos)
        return std::nullopt;
    return int(step);
}

// The music a range command works on.
struct ResolvedRange {
    std::optional<Range> range;
    std::string error;
};

ResolvedRange resolveRange(const Editor& e, const Args& args)
{
    if (!args.has("target") && e.doc.selection)
        return {e.doc.selection, ""};
    const std::string target = args.text(args.has("target") ? "target" : "else");
    if (target.empty())
        return {std::nullopt, "Nothing is selected."};
    const Score& score = e.score();
    const int count = args.number("count").value_or(1);
    if (count < 1)
        return {std::nullopt, "The count must be at least 1."};
    const Moment cursor = e.currentMoment();
    if (target == "staff")
        return {Range{e.doc.staff, {0, 0}, {score.barCount(), 0}}, ""};
    if (cursor.bar >= score.barCount())
        return {std::nullopt, "The cursor is at the end of the score."};
    if (target == "bar") {
        const int end = int(std::min<int64_t>(int64_t(cursor.bar) + count, score.barCount()));
        return {Range{e.doc.staff, {cursor.bar, 0}, {end, 0}}, ""};
    }
    if (target == "note") {
        Moment end = cursor;
        for (int i = 0; i < count; ++i) {
            const auto next = nextMoment(score, e.doc.staff, e.doc.voice, end);
            if (!next) {
                end = {score.barCount(), 0};
                break;
            }
            end = *next;
        }
        // Single notes are those of the current voice. Bars and selections have all voices.
        return {Range{e.doc.staff, cursor, end, 0, e.doc.voice}, ""};
    }
    return {std::nullopt, "Unknown target: " + target};
}

// The same for commands that copy, which take whole triplets only.
ResolvedRange resolveCopy(const Editor& e, const Args& args)
{
    ResolvedRange out = resolveRange(e, args);
    if (out.range)
        out.range = wholeTriplets(e.score(), *out.range);
    return out;
}

std::string describeLength(const Score& score, const Range& range)
{
    if (range.start.offset == Fraction(0) && range.end.offset == Fraction(0))
        return plural(range.end.bar - range.start.bar, "bar");
    return plural(int((distance(score, range.start, range.end) * Fraction(4)).toDouble() + 0.5), "beat");
}

// The written staff position that a new note's octave is measured from.
int referencePosition(const Editor& e)
{
    const Score& score = e.score();
    const int staff = e.doc.staff;
    std::optional<Moment> at = e.doc.lastEntered;
    if (!at)
        at = previousMoment(score, staff, e.doc.voice, e.doc.cursor);
    while (at) {
        const Event* event = eventAt(score, staff, e.doc.voice, *at);
        if (event && !event->isRest())
            return score.written(staff, at->bar, event->notes.front().pitch()).diatonic();
        at = previousMoment(score, staff, e.doc.voice, *at);
    }
    return score.middleLineAt(staff, e.doc.cursor);
}

void moveCursor(Editor& e, Moment to)
{
    e.doc.mark.reset();
    e.doc.cursor = to;
    e.doc.lastEntered.reset();
    e.doc.selection.reset();
    e.anchor.reset();
}

// Selects from the anchor to the cursor, including both notes and every staff in between.
void selectFromAnchor(Editor& e)
{
    const Score& score = e.score();
    const Anchor& anchor = *e.anchor;
    const auto ends = [&](int staff, Moment at) {
        Fraction start;
        const Event* event = eventAt(score, staff, e.doc.voice, at, &start);
        if (anchor.wholeBars || !event)
            return std::pair(Moment{at.bar, 0}, Moment{at.bar + 1, 0});
        return std::pair(Moment{at.bar, start}, advance(score, {at.bar, start}, event->length()));
    };
    const auto a = ends(anchor.staff, anchor.at);
    const auto b = ends(e.doc.staff, e.doc.cursor);
    const auto [top, bottom] = std::minmax(anchor.staff, e.doc.staff);
    const auto voice = e.doc.selection ? e.doc.selection->voice : std::nullopt;
    // While writing, the cursor can be after the last bar.
    const Moment end{e.score().barCount(), 0};
    e.doc.selection = Range{top, std::min(a.first, b.first), std::min(std::max(a.second, b.second), end), bottom - top, voice};
    if (e.doc.selection->start >= end)
        e.doc.selection.reset();
}

bool extends(const Editor& e, const Args& args)
{
    return args.has("extend") || (e.anchor && e.anchor->keep);
}

// Moves the cursor, and either extends the selection or drops it.
void moveOrExtend(Editor& e, const Args& args, int staff, Moment to, bool wholeBars = false)
{
    if (!extends(e, args)) {
        e.doc.staff = staff;
        moveCursor(e, to);
        return;
    }
    if (!e.anchor)
        e.anchor = Anchor{e.doc.staff, e.currentMoment(), false, wholeBars};
    e.anchor->wholeBars = wholeBars;
    const int last = e.score().barCount() - 1;
    e.doc.staff = staff;
    e.doc.cursor = to.bar > last ? Moment{last, 0} : to;
    e.doc.lastEntered.reset();
    if (e.anchor->at.bar > last)
        e.anchor->at = {last, 0};
    selectFromAnchor(e);
}

// The start of the current note. While writing, the cursor can be inside a longer note or rest.
Moment currentStart(const Editor& e)
{
    Moment at = e.currentMoment();
    eventAt(e.score(), e.doc.staff, e.doc.voice, at, &at.offset);
    return at;
}

void leaveWriteMode(Editor& e)
{
    e.mode = Mode::Edit;
    e.inputAccidental.reset();
    e.doc.slurNext = false;
    e.doc.slurFrom.reset();
}

Result selectMode(Editor& e, const Args&)
{
    if (e.mode == Mode::Write) {
        e.doc.cursor = currentStart(e);
        leaveWriteMode(e);
    }
    if (e.anchor && e.anchor->keep) {
        moveCursor(e, e.doc.cursor);
        return {};
    }
    e.anchor = Anchor{e.doc.staff, e.doc.cursor, true, false};
    moveOrExtend(e, {}, e.doc.staff, e.doc.cursor);
    return {};
}

const char* const outOfReach = "That is as far as notes can go.";

bool playable(const Pitch& p)
{
    return p.midi() >= 0 && p.midi() <= 127;
}

Result writeAtCursor(Editor& e, const std::vector<NewNote>& notes)
{
    const Moment at = e.doc.cursor;
    auto written = writeNote(e.score(), e.doc.staff, e.doc.voice, at, e.inputDuration, e.inputTuplet, notes);
    if (!written)
        return Result::fail(std::string("A ") + (e.inputTuplet == 5 ? "quintuplet" : "triplet") + " of that length does not fit in this bar.");
    e.doc.score = std::move(written->score);
    e.doc.lastEntered = at;
    e.doc.cursor = written->end;
    e.doc.selection.reset();
    if (e.doc.slurNext && !notes.empty()) {
        e.doc.slurNext = false;
        e.doc.slurFrom = at;
    }
    return {};
}

Result enterNote(Editor& e, const Args& args)
{
    const auto step = stepArg(args);
    if (!step)
        return Result::fail("Unknown note name.");
    const int position = Pitch::nearest(referencePosition(e), *step);
    const int alter = e.inputAccidental.value_or(alterInForce(e.score(), e.doc.staff, e.doc.cursor, position));
    const Pitch pitch = e.score().sounding(e.doc.staff, e.doc.cursor.bar, Pitch::fromDiatonic(position, alter));
    if (!playable(pitch))
        return Result::fail(outOfReach);
    e.inputAccidental.reset();
    return writeAtCursor(e, {{pitch, false}});
}

Result addNoteToChord(Editor& e, const Args& args)
{
    const auto step = stepArg(args);
    if (!step)
        return Result::fail("Unknown note name.");
    const Moment at = e.currentMoment();
    const int top = e.score().written(e.doc.staff, at.bar, e.currentEvent()->notes.back().pitch()).diatonic();
    const int up = Pitch::stepOf(*step - top);
    const int position = top + (up == 0 ? 7 : up);
    const int alter = e.inputAccidental.value_or(alterInForce(e.score(), e.doc.staff, at, position));
    const Pitch pitch = e.score().sounding(e.doc.staff, at.bar, Pitch::fromDiatonic(position, alter));
    if (!playable(pitch))
        return Result::fail(outOfReach);
    e.inputAccidental.reset();
    e.doc.score = addToChord(e.score(), e.doc.staff, e.doc.voice, at, pitch);
    return {};
}

// Rewrites the current note or rest with another length.
Result changeLength(Editor& e, Duration duration)
{
    e.doc.score = withLength(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(), duration);
    return {};
}

Result setNoteDuration(Editor& e, const Args& args)
{
    const auto duration = durationArg(args);
    return duration ? changeLength(e, *duration) : Result::fail("Unknown note value.");
}

// None, one, two, none. A 32nd with two dots would be too fine to write.
void cycleDots(Duration& duration)
{
    const int most = duration.value >= NoteValue::ThirtySecond ? 1 : 2;
    duration.dots = duration.dots >= most ? 0 : duration.dots + 1;
}

Result toggleNoteDot(Editor& e, const Args&)
{
    Duration duration = e.currentEvent()->duration;
    cycleDots(duration);
    return changeLength(e, duration);
}

Result setNoteAccidental(Editor& e, const Args& args)
{
    int alter = args.number("alter").value_or(0);
    const int staff = e.doc.staff;
    const int bar = e.currentMoment().bar;
    const auto& notes = e.currentEvent()->notes;
    // Pressing the same key again makes it double.
    if (std::ranges::all_of(notes, [&](const Note& n) { return e.score().written(staff, bar, n.pitch()).alter == alter; }))
        alter *= 2;
    bool ok = true;
    Score changed = mapTiedEvent(e.score(), staff, e.doc.voice, e.currentMoment(), [&](const Pitch& p, int at) {
        Pitch written = e.score().written(staff, at, p);
        written.alter = alter;
        const Pitch sounding = e.score().sounding(staff, at, written);
        ok = ok && playable(sounding);
        return sounding;
    });
    if (!ok)
        return Result::fail(outOfReach);
    e.doc.score = std::move(changed);
    return {};
}

Result toggleNoteTie(Editor& e, const Args&)
{
    auto changed = toggleTie(e.score(), e.doc.staff, e.doc.voice, e.currentMoment());
    if (!changed)
        return Result::fail("The next note has a different pitch, so there is nothing to tie.");
    e.doc.score = std::move(*changed);
    return {};
}

// Writes the last note once more, tied to it.
Result writeTied(Editor& e, const Args&)
{
    const int staff = e.doc.staff;
    const int voice = e.doc.voice;
    const auto before = previousMoment(e.score(), staff, voice, e.doc.cursor);
    const Event* event = before ? eventAt(e.score(), staff, voice, *before) : nullptr;
    if (!event || event->isRest())
        return Result::fail("There is no note before the cursor to tie to.");
    std::vector<NewNote> notes;
    for (const Note& note : event->notes)
        notes.push_back({note.pitch(), false});
    const bool alreadyTied = std::ranges::any_of(event->notes, &Note::tiedToNext);
    writeAtCursor(e, notes);
    const Event* now = eventAt(e.score(), staff, voice, *before);
    if (!alreadyTied || !std::ranges::any_of(now->notes, &Note::tiedToNext)) {
        if (auto tied = toggleTie(e.score(), staff, voice, *before))
            e.doc.score = std::move(*tied);
    }
    return {};
}

// Moves the selected notes, or else the current one.
Result movePitches(Editor& e, const std::function<Pitch(const Pitch&, const BarInfo&)>& move)
{
    bool ok = true;
    const auto change = [&](const Pitch& p, const BarInfo& bar) {
        const Pitch moved = move(p, bar);
        ok = ok && playable(moved);
        return moved;
    };
    Score changed = e.doc.selection ? mapPitches(e.score(), *e.doc.selection, change)
                                    : mapTiedEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(),
                                                   [&](const Pitch& p, int bar) { return change(p, e.score().barInfo[bar]); });
    if (!ok)
        return Result::fail(outOfReach);
    e.doc.score = std::move(changed);
    return {};
}

Result moveNote(Editor& e, const Args& args)
{
    if (const auto semitones = args.number("semitones")) {
        return movePitches(e, [&](const Pitch& p, const BarInfo& bar) {
            return transposeSemitones(p, *semitones, bar.fifths);
        });
    }
    const int steps = args.number("steps").value_or(1);
    return movePitches(e, [&](const Pitch& p, const BarInfo& bar) { return transposeDiatonic(p, steps, bar.fifths); });
}

Result makeRest(Editor& e, const Args&)
{
    // Written again and not cleared, because clearing would join it with the rests next to it.
    const Event& event = *e.currentEvent();
    const Moment at = e.currentMoment();
    e.doc.score = event.triplet
        ? clearRange(e.score(), {e.doc.staff, at, advance(e.score(), at, event.length()), 0, e.doc.voice})
        : writeEvent(e.score(), e.doc.staff, e.doc.voice, at, event.length(), {});
    return {};
}

Result repeatMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveCopy(e, args);
    if (!range)
        return Result::fail(error);
    e.doc.score = copyRange(e.score(), *range, range->staff, range->end);
    return {true, "Repeated " + describeLength(e.score(), *range) + "."};
}

// The octave shift that fits the notes into the instrument's range, as small as possible.
int octavesToFit(const Score& score, const Range& range, const Instrument& instrument)
{
    int low = 127;
    int high = 0;
    bool any = false;
    mapPitches(score, range, [&](const Pitch& p, const BarInfo&) {
        low = std::min(low, p.midi());
        high = std::max(high, p.midi());
        any = true;
        return p;
    });
    if (!any)
        return 0;
    const auto misfit = [&](int octaves) {
        return std::max(0, instrument.lowestMidi - (low + 12 * octaves))
            + std::max(0, high + 12 * octaves - instrument.highestMidi);
    };
    int best = 0;
    for (int octaves : {-1, 1, -2, 2, -3, 3, -4, 4}) {
        if (misfit(octaves) < misfit(best))
            best = octaves;
    }
    return best;
}

Result sendMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveCopy(e, args);
    if (!range)
        return Result::fail(error);
    // `toStaff` is a choice from the list; `to` is a name, which picks the best match.
    std::vector<int> targets = sendTargets(e, args.has("toStaff") ? "" : args.text("to"));
    if (args.has("toStaff"))
        std::erase_if(targets, [&](int staff) { return staff != args.number("toStaff"); });
    if (targets.empty())
        return Result::fail("No other instrument matches \"" + args.text("to") + "\".");
    const int to = targets.front();
    const int staves = std::min(range->moreStaves + 1, e.score().staffCount() - to);

    Score changed = copyRange(e.score(), *range, to, range->start);
    std::string moved;
    for (int staff = to; staff < to + staves; ++staff) {
        const Instrument& instrument = e.score().staves[staff]->instrument;
        const Range copy{staff, range->start, range->end, 0, range->voice};
        const int octaves = octavesToFit(changed, copy, instrument);
        if (octaves == 0)
            continue;
        changed = mapPitches(changed, copy, [&](const Pitch& p, const BarInfo& bar) {
            return transposeDiatonic(p, 7 * octaves, bar.fifths);
        });
        moved += ", " + plural(std::abs(octaves), "octave") + (octaves > 0 ? " up" : " down") + " to fit its range";
    }
    e.doc.score = std::move(changed);
    e.doc.staff = to;
    e.doc.cursor = range->start;
    e.doc.lastEntered.reset();
    e.doc.selection = Range{to, range->start, range->end, staves - 1, range->voice};
    e.anchor.reset();
    std::string message = "Sent " + describeLength(e.score(), *range) + " to " + e.score().staffName(to) + moved + ".";
    if (staves <= range->moreStaves)
        message += " " + plural(range->moreStaves + 1 - staves, "staff did", "staves did") + " not fit.";
    return {true, message};
}

Result transposeMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveRange(e, args);
    if (!range)
        return Result::fail(error);
    const auto interval = args.number("interval");
    if (const auto fifths = interval ? std::nullopt : keyFromText(args.text("interval"))) {
        KeyChange changed = transposeToKey(e.score(), *range, *fifths);
        bool ok = true;
        mapPitches(changed.score, *range, [&](const Pitch& p, const BarInfo&) {
            ok = ok && playable(p);
            return p;
        });
        if (!ok)
            return Result::fail("Some notes would go too high or too low.");
        e.doc.score = std::move(changed.score);
        return {true, "Transposed " + describeLength(e.score(), *range)
                          + (changed.keyChanged ? " to the new key." : ". The key signature stays, because other staves use it too.")};
    }
    if (!interval || std::abs(*interval) < 2 || std::abs(*interval) > 50)
        return Result::fail("Type an interval such as 3, or -8 for an octave down, or a key such as D or F#m.");
    const int steps = *interval > 0 ? *interval - 1 : *interval + 1;
    bool ok = true;
    Score changed = mapPitches(e.score(), *range, [&](const Pitch& p, const BarInfo& bar) {
        const Pitch moved = transposeDiatonic(p, steps, bar.fifths);
        ok = ok && playable(moved);
        return moved;
    });
    if (!ok)
        return Result::fail("Some notes would go too high or too low.");
    e.doc.score = std::move(changed);
    return {true, "Transposed " + describeLength(e.score(), *range) + "."};
}

Result moveByNote(Editor& e, const Args& args)
{
    const bool forward = args.number("by").value_or(1) > 0;
    // In write mode the cursor sits after the last note, so stepping back from it lands on that note.
    const Moment from = e.doc.cursor;
    auto to = forward ? nextMoment(e.score(), e.doc.staff, e.doc.voice, from)
                      : previousMoment(e.score(), e.doc.staff, e.doc.voice, from);
    if (!to && forward && e.mode == Mode::Write && !extends(e, args))
        to = Moment{e.score().barCount(), 0};
    moveOrExtend(e, args, e.doc.staff, to.value_or(from));
    return {};
}

Result moveByBar(Editor& e, const Args& args)
{
    const int last = e.score().barCount() - 1;
    int bar = e.doc.cursor.bar + args.number("by").value_or(1);
    // The first step selects the bar that the cursor is in.
    if (extends(e, args) && !(e.anchor && e.anchor->wholeBars))
        bar = e.doc.cursor.bar;
    moveOrExtend(e, args, e.doc.staff, {std::clamp(bar, 0, last), 0}, true);
    return {};
}

Result moveByStaff(Editor& e, const Args& args)
{
    const int staff = e.doc.staff + args.number("by").value_or(1);
    if (staff < 0 || staff >= e.score().staffCount())
        return Result::fail("There are no more staves in that direction.");
    const Moment at = e.doc.cursor;
    // Other staves mostly have one voice only.
    if (e.mode == Mode::Edit && !extends(e, args))
        e.doc.voice = 0;
    Fraction start;
    eventAt(e.score(), staff, e.doc.voice, at, &start);
    moveOrExtend(e, args, staff, {at.bar, start}, e.anchor && e.anchor->wholeBars);
    return {};
}

// A place in the score, as `staff`, `bar` (from 0), `offset` in whole notes ("3/8") and perhaps `voice`
// (from 0). Places between 64ths exist only where something in a triplet starts.
std::optional<Moment> placeArg(const Editor& e, const Args& args)
{
    const int staff = args.number("staff").value_or(-1);
    const int bar = args.number("bar").value_or(-1);
    const std::string offset = args.text("offset");
    const size_t slash = offset.find('/');
    if (staff < 0 || staff >= e.score().staffCount() || bar < 0 || bar >= e.score().barCount()
        || slash == std::string::npos)
        return std::nullopt;
    const auto num = Args{{"n", offset.substr(0, slash)}}.number("n");
    const auto den = Args{{"n", offset.substr(slash + 1)}}.number("n");
    const int voice = args.number("voice").value_or(e.doc.voice);
    if (!num || !den || *num < 0 || *den < 1 || Fraction(*num, *den) >= e.score().barInfo[bar].length() || voice < 0
        || voice >= maxVoices)
        return std::nullopt;
    Fraction start;
    if (!Fraction(*num, *den).isMultipleOf({1, 64})
        && !(eventAt(e.score(), staff, voice, {bar, {*num, *den}}, &start) && start == Fraction(*num, *den)))
        return std::nullopt;
    return Moment{bar, {*num, *den}};
}

Result placeCursor(Editor& e, const Args& args)
{
    const auto at = placeArg(e, args);
    if (!at)
        return Result::fail("That place is not in the score.");
    Fraction start;
    const int staff = *args.number("staff");
    if (!args.has("extend")) {
        e.anchor.reset();
        e.doc.voice = args.number("voice").value_or(e.doc.voice);
    }
    eventAt(e.score(), staff, e.doc.voice, *at, &start);
    moveOrExtend(e, args, staff, {at->bar, start});
    return {};
}

// Writes a note at a place, as with the mouse. `position` is the line or space as written.
Result placeNote(Editor& e, const Args& args)
{
    const auto at = placeArg(e, args);
    const auto written = args.number("position");
    if (!at || !written)
        return Result::fail("That place is not in the score.");
    const int staff = *args.number("staff");
    const Pitch pitch = e.score().sounding(staff, at->bar, Pitch::fromDiatonic(*written, e.inputAccidental.value_or(
        alterInForce(e.score(), staff, *at, *written))));
    if (!playable(pitch))
        return Result::fail(outOfReach);
    e.inputAccidental.reset();
    Fraction start;
    const Event* event = eventAt(e.score(), staff, e.doc.voice, *at, &start);
    e.doc.staff = staff;
    e.doc.cursor = *at;
    if (event && !event->isRest() && start == at->offset && event->duration == e.inputDuration) {
        // On top of a note of the same length, it joins the chord.
        e.doc.score = addToChord(e.score(), staff, e.doc.voice, *at, pitch);
        e.doc.lastEntered = *at;
        e.doc.cursor = advance(e.score(), *at, eventAt(e.score(), staff, e.doc.voice, *at)->length());
        e.doc.selection.reset();
        return {};
    }
    return writeAtCursor(e, {{pitch, false}});
}

// Bars from the selection, or from the cursor's bar up to where `same` stops being true.
std::pair<int, int> barsFor(const Editor& e, const std::function<bool(const BarInfo&, const BarInfo&)>& same)
{
    const std::vector<BarInfo>& info = e.score().barInfo;
    if (const auto& s = e.doc.selection)
        return {s->start.bar, std::min(s->end.bar + (s->end.offset > Fraction(0) ? 1 : 0), e.score().barCount())};
    const int first = std::min(e.currentMoment().bar, e.score().barCount() - 1);
    int end = first + 1;
    while (end < e.score().barCount() && same(info[first], info[end]))
        ++end;
    return {first, end};
}

std::string describeBars(const Score& score, int first, int end)
{
    if (end - first == 1)
        return score.barName(first);
    const std::string last = std::to_string(score.barNumber(end - 1));
    return score.barNumber(first) == 0 ? "the pickup bar to bar " + last
                                       : "bars " + std::to_string(score.barNumber(first)) + " to " + last;
}

// The last bar that the selection has music of, or the current one.
int lastBar(const Editor& e)
{
    const int last = e.score().barCount() - 1;
    if (const auto& s = e.doc.selection)
        return std::min(s->end.offset > Fraction(0) ? s->end.bar : s->end.bar - 1, last);
    return std::min(e.currentMoment().bar, last);
}

int firstBar(const Editor& e) { return e.doc.selection ? e.doc.selection->start.bar : lastBar(e); }

Result setKey(Editor& e, const Args& args)
{
    const auto fifths = keyFromText(args.text("key"));
    if (!fifths)
        return Result::fail("Type a key such as D, Bb or F#m.");
    const auto [first, end] = barsFor(e, [](const BarInfo& a, const BarInfo& b) { return a.fifths == b.fifths; });
    e.doc.score = withKey(e.score(), first, end, *fifths);
    return {true, "Changed the key of " + describeBars(e.score(), first, end) + "."};
}

Result setTime(Editor& e, const Args& args)
{
    const auto info = timeFromText(args.text("time"));
    if (!info)
        return Result::fail("Type a time signature such as 3/4 or 6/8.");
    const auto [first, end] = barsFor(e, [](const BarInfo& a, const BarInfo& b) { return a.sameTime(b); });
    const int before = e.score().barCount();
    e.doc.score = withTime(e.score(), first, end, info->beats, info->beatUnit);
    moveCursor(e, {first, 0});
    return {true, "Changed the time signature of " + describeBars(e.score(), first, end + e.score().barCount() - before) + "."};
}

// After copying or deleting, the next movement starts from the top left of the music.
void goToStartOfSelection(Editor& e)
{
    e.anchor.reset();
    if (!e.doc.selection)
        return;
    e.doc.staff = e.doc.selection->staff;
    e.doc.cursor = e.doc.selection->start;
    e.doc.lastEntered.reset();
}

Result copyMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveCopy(e, args);
    if (!range)
        return Result::fail(error);
    e.clipboard = Clipping{e.score(), *range};
    goToStartOfSelection(e);
    return {true, "Copied " + describeLength(e.score(), *range) + "."};
}

Result deleteMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveRange(e, args);
    if (!range)
        return Result::fail(error);
    e.doc.score = clearRange(e.score(), *range);
    goToStartOfSelection(e);
    return {true, "Deleted " + describeLength(e.score(), *range) + "."};
}

Result cutMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveCopy(e, args);
    const Result copied = copyMusic(e, args);
    if (!copied.ok)
        return copied;
    e.doc.score = clearRange(e.score(), *range);
    return {true, "Cut " + describeLength(e.score(), *range) + "."};
}

Result pasteMusic(Editor& e, const Args&)
{
    if (!e.clipboard)
        return Result::fail("Nothing has been copied yet.");
    const Clipping& clip = *e.clipboard;
    // Music of one voice goes to the current voice.
    const std::optional<int> voice = clip.range.voice ? std::optional(e.doc.voice) : std::nullopt;
    const int staff = e.doc.selection ? e.doc.selection->staff : e.doc.staff;
    const int staves = std::min(clip.range.moreStaves + 1, e.score().staffCount() - staff);
    Moment to = e.doc.selection ? e.doc.selection->start
        : e.mode == Mode::Write ? e.doc.cursor
                                : e.currentMoment();
    if (to.bar < e.score().barCount())
        to = pastePlace(e.score(), staff, staves - 1, voice, to);
    const Fraction length = distance(clip.score, clip.range.start, clip.range.end);
    e.doc.score = pasteRange(e.score(), clip.score, clip.range, staff, to, voice);
    const Range pasted{staff, to, advance(e.score(), to, length), staves - 1, voice};
    moveCursor(e, e.mode == Mode::Write ? pasted.end : to);
    e.doc.staff = staff;
    if (e.mode == Mode::Edit)
        e.doc.selection = pasted;
    std::string message = "Pasted " + describeLength(clip.score, clip.range) + ".";
    if (staves <= clip.range.moreStaves)
        message += " " + plural(clip.range.moreStaves + 1 - staves, "staff did", "staves did") + " not fit.";
    return {true, message};
}

Result insertEmptyBars(Editor& e, const Args& args)
{
    Moment at = e.doc.selection ? e.doc.selection->start : e.currentMoment();
    const Range one{e.doc.staff, {at.bar, 0}, {at.bar + 1, 0}};
    const Range& like = e.doc.selection ? *e.doc.selection : one;
    const int count = args.number("count").value_or(
        like.end.bar + (like.end.offset > Fraction(0) ? 1 : 0) - like.start.bar);
    if (count < 1 || count > 1000)
        return Result::fail("Type a number of bars from 1 to 1000.");
    if (at.bar == 0 && e.score().barInfo[0].pickup)
        at.bar = 1; // nothing comes before a pickup bar
    e.doc.score = insertBars(e.score(), at.bar, count);
    moveCursor(e, {at.bar, 0});
    return {true, "Inserted " + plural(count, "bar") + " at " + e.score().barName(at.bar) + "."};
}

Result appendBar(Editor& e, const Args&)
{
    e.doc.score = insertBars(e.score(), e.score().barCount(), 1);
    return {true, "Added " + e.score().barName(e.score().barCount() - 1) + "."};
}

Result removeWholeBars(Editor& e, const Args& args)
{
    const auto [range, error] = resolveRange(e, args);
    if (!range)
        return Result::fail(error);
    const int first = range->start.bar;
    const int end = range->end.bar + (range->end.offset > Fraction(0) ? 1 : 0);
    e.doc.score = removeBars(e.score(), first, end);
    moveCursor(e, {std::min(first, e.score().barCount() - 1), 0});
    return {true, "Removed " + plural(end - first, "bar") + " from every staff."};
}

// The staves whose name fits a text, those that start with it first.
std::vector<int> stavesNamed(const Score& score, const std::string& text)
{
    const std::string wanted = lower(text);
    std::vector<int> startsWith;
    std::vector<int> contains;
    for (int i = 0; i < score.staffCount(); ++i) {
        const size_t at = lower(score.staffName(i)).find(wanted);
        if (at != std::string::npos)
            (at == 0 ? startsWith : contains).push_back(i);
    }
    startsWith.insert(startsWith.end(), contains.begin(), contains.end());
    return startsWith;
}

Result goTo(Editor& e, const Args& args)
{
    const Score& score = e.score();
    if (const auto bar = args.number("bar")) {
        const auto found = score.barWithNumber(*bar);
        if (!found) {
            return Result::fail("Type a bar number from " + std::to_string(score.barNumber(0)) + " to "
                                + std::to_string(score.barNumber(score.barCount() - 1)) + ".");
        }
        moveCursor(e, {*found, 0});
        return {};
    }
    const std::string text = lower(args.text("bar"));
    for (int bar = 0; bar < score.barCount(); ++bar) {
        if (!text.empty() && lower(score.rehearsalMark(bar)) == text) {
            moveCursor(e, {bar, 0});
            return {};
        }
    }
    const std::vector<int> staves = text.empty() ? std::vector<int>{} : stavesNamed(score, text);
    if (staves.empty())
        return Result::fail("Type a bar number, a rehearsal mark or the name of an instrument.");
    e.doc.staff = staves.front();
    e.doc.voice = 0;
    Fraction start;
    eventAt(score, e.doc.staff, 0, e.doc.cursor, &start);
    moveCursor(e, {std::min(e.doc.cursor.bar, score.barCount() - 1), start});
    return {};
}

Result enterWriteMode(Editor& e, const Args&)
{
    moveCursor(e, e.doc.selection ? e.doc.selection->start : e.doc.cursor);
    e.mode = Mode::Write;
    return {};
}

Result enterEditMode(Editor& e, const Args&)
{
    if (e.mode == Mode::Write) {
        const int last = e.score().barCount() - 1;
        const Moment at = currentStart(e);
        moveCursor(e, at.bar > last ? Moment{last, 0} : at);
        leaveWriteMode(e);
    } else {
        e.doc.mark.reset();
        e.doc.selection.reset();
        e.anchor.reset();
    }
    return {};
}

Result setVoice(Editor& e, const Args& args)
{
    const int voice = args.number("voice").value_or(0) - 1;
    if (voice < 0 || voice >= maxVoices)
        return Result::fail("There are four voices.");
    e.doc.voice = voice;
    e.doc.slurNext = false;
    e.doc.slurFrom.reset();
    Moment at = e.currentMoment();
    Fraction start;
    const Event* event = eventAt(e.score(), e.doc.staff, voice, at, &start);
    // While writing, a new voice can start anywhere in the bar, except between the notes of a triplet.
    if (e.mode == Mode::Edit || (event && event->triplet))
        at.offset = start;
    else if (at.bar < e.score().barCount())
        at = pastePlace(e.score(), e.doc.staff, 0, voice, at);
    e.doc.cursor = at;
    e.doc.lastEntered.reset();
    return {true, "Voice " + std::to_string(voice + 1) + "."};
}

Result selectAll(Editor& e, const Args&)
{
    if (e.mode == Mode::Write)
        leaveWriteMode(e);
    e.doc.staff = 0;
    moveCursor(e, {0, 0});
    e.anchor = Anchor{0, {0, 0}, false, true};
    e.doc.selection = Range{0, {0, 0}, {e.score().barCount(), 0}, e.score().staffCount() - 1};
    return {};
}

Result selectVoice(Editor& e, const Args&)
{
    std::optional<int>& voice = e.doc.selection->voice;
    voice = voice ? std::nullopt : std::optional(e.doc.voice);
    return {true, voice ? "Only voice " + std::to_string(*voice + 1) + " is selected." : "All voices are selected."};
}

Result toggleInputTriplet(Editor& e, const Args& args)
{
    const int notes = args.number("notes").value_or(3);
    e.inputTuplet = e.inputTuplet == notes ? 0 : notes == 5 ? 5 : 3;
    return {};
}

Result toggleNoteTriplet(Editor& e, const Args& args)
{
    const int notes = args.number("notes").value_or(3) == 5 ? 5 : 3;
    auto changed = toggleTriplet(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(), notes);
    if (!changed)
        return Result::fail(notes == 5 ? "A quintuplet needs a note without dots that is at least a 16th." : "A triplet needs a note without dots.");
    const auto place = tripletAt(e.score(), e.doc.staff, e.doc.voice, e.currentMoment());
    e.doc.score = std::move(*changed);
    if (place)
        moveCursor(e, {e.currentMoment().bar, place->first});
    return {};
}

// While writing: starts a slur at the next note, or ends it at the last one.
Result writeSlur(Editor& e, const Args&)
{
    Document& doc = e.doc;
    if (doc.slurNext || (doc.slurFrom && !(doc.lastEntered && *doc.lastEntered > *doc.slurFrom))) {
        doc.slurNext = false;
        doc.slurFrom.reset();
        return {true, "No slur."};
    }
    if (!doc.slurFrom) {
        doc.slurNext = true;
        return {true, "The slur starts at the next note."};
    }
    const Event* last = e.currentEvent();
    if (!last || last->isRest())
        return Result::fail("A slur cannot end on a rest.");
    const Moment from = *doc.slurFrom;
    const Moment to = *doc.lastEntered;
    doc.slurFrom.reset();
    doc.score = mapNotes(e.score(), {doc.staff, from, advance(e.score(), to, last->length()), 0, doc.voice},
                         [&](Event& event, int, Moment at) {
                             event.slurStart = at == from;
                             event.slurEnd = at == to || (at == from && event.slurEnd);
                         });
    return {true, "The slur ends here."};
}

// The notes that a marking goes to: the selection, or else the current one.
Range markedRange(const Editor& e)
{
    if (e.doc.selection)
        return *e.doc.selection;
    const Moment at = e.currentMoment();
    const Event* event = e.currentEvent();
    const Fraction length = event ? event->length() : e.score().barInfo[at.bar].length() - at.offset;
    return {e.doc.staff, at, advance(e.score(), at, length), 0, e.doc.voice};
}

std::string noNoteInRange(const Editor& e)
{
    if (!e.doc.selection)
        return noNote(e);
    bool any = false;
    mapNotes(e.score(), *e.doc.selection, [&](Event&, int, Moment) { any = true; });
    return any ? "" : "There are no notes in the selection.";
}

std::string noPlace(const Editor& e)
{
    return e.doc.selection || e.currentMoment().bar < e.score().barCount() ? "" : "The cursor is at the end of the score.";
}

// Adds a sign to notes, or removes it if all of them have it.
Result toggleSignOn(Editor& e, unsigned sign, const std::string& name)
{
    const Range range = markedRange(e);
    const bool needsChord = sign & arpeggios;
    bool any = false;
    bool all = true;
    const auto each = [&](const std::function<void(Event&, int, Moment)>& change) {
        return mapNotes(e.score(), range, [&](Event& event, int voice, Moment at) {
            if (!needsChord || event.notes.size() > 1)
                change(event, voice, at);
        });
    };
    each([&](Event& event, int, Moment) {
        any = true;
        all = all && (event.articulations & sign);
    });
    if (!any)
        return Result::fail("An arpeggio needs a chord.");
    if (sign == Glissando && !e.doc.selection) {
        const auto next = nextMoment(e.score(), range.staff, *range.voice, range.start);
        const Event* to = next ? eventAt(e.score(), range.staff, *range.voice, *next) : nullptr;
        if (!all && (!to || to->isRest()))
            return Result::fail("A glissando needs a note after this one.");
    }
    e.doc.score = each([&](Event& event, int, Moment) {
        // A new one of a kind starts at its standard height, in place of the old one.
        if (all || !(event.articulations & sign)) {
            std::erase_if(event.lifts, [&](const auto& lift) { return lift.first & groupOf(sign); });
            if (sign & ornaments) {
                event.ornamentAbove.reset();
                event.ornamentBelow.reset();
            }
        }
        event.articulations = (event.articulations & ~groupOf(sign)) | (all ? 0u : sign);
    });
    const bool withArticle = sign & ~unsigned(Staccato | Tenuto | Accent | Marcato | Fermata);
    const std::string article = !withArticle ? "" : std::string("aeiou").find(name[0]) != std::string::npos ? "an " : "a ";
    return {true, (all ? "Removed the " : "Added " + article) + name + "."};
}

const std::map<std::string, Articulation>& signKinds()
{
    static const std::map<std::string, Articulation> known = {
        {"staccato", Staccato}, {"tenuto", Tenuto}, {"accent", Accent}, {"marcato", Marcato}, {"fermata", Fermata},
        {"trill", Trill}, {"turn", Turn}, {"invertedTurn", InvertedTurn}, {"mordent", Mordent}, {"shortTrill", ShortTrill},
        {"tremolo1", Tremolo1}, {"tremolo2", Tremolo2}, {"tremolo3", Tremolo3},
        {"arpeggio", Arpeggio}, {"arpeggioUp", ArpeggioUp}, {"arpeggioDown", ArpeggioDown}, {"glissando", Glissando},
        {"breath", BreathMark}, {"caesura", Caesura}, {"downBow", DownBow}, {"upBow", UpBow}, {"harmonic", Harmonic},
        {"stopped", Stopped}, {"snapPizzicato", SnapPizzicato}};
    return known;
}

auto markSign(const char* what)
{
    return [what](Editor& e, const Args& args) {
        const auto found = signKinds().find(args.text("kind"));
        if (found == signKinds().end())
            return Result::fail(std::string("Unknown ") + what + ".");
        return toggleSignOn(e, found->second, lower(nameOfSign(found->second)));
    };
}

// For the notes that an ornament adds: the one above, or the one below.
Result markOrnamentAccidental(Editor& e, const Args& args)
{
    const int alter = std::clamp(args.number("alter").value_or(0), -1, 1);
    const std::string side = args.text("side");
    const auto slot = [&](Event& event) -> std::optional<int>& {
        const bool below = side.empty() ? bool(event.articulations & Mordent) : side == "below";
        return below ? event.ornamentBelow : event.ornamentAbove;
    };
    const Range range = markedRange(e);
    bool any = false;
    bool all = true;
    const auto each = [&](const std::function<void(Event&)>& change) {
        return mapNotes(e.score(), range, [&](Event& event, int, Moment) {
            if (event.articulations & ornaments)
                change(event);
        });
    };
    each([&](Event& event) {
        any = true;
        all = all && slot(event) == alter;
    });
    if (!any)
        return Result::fail("There is no ornament here. Add a trill, a turn or a mordent first.");
    e.doc.score = each([&](Event& event) { slot(event) = all ? std::nullopt : std::optional(alter); });
    const std::string name = alter > 0 ? "sharp" : alter < 0 ? "flat" : "natural";
    return {true, (all ? "Removed the " : "Added a ") + name + (all ? " from" : " to") + " the ornament."};
}

// An 8va line or a pedal: over the selection, or else to the end of the bar.
Result markLine(Editor& e, const Args& args)
{
    const std::string kind = args.text("kind");
    const bool pedal = kind == "pedal";
    if (!pedal && octavesOf(kind) == 0)
        return Result::fail("Unknown line.");
    const Range range = markedRange(e);
    const Moment end = e.doc.selection ? std::min(range.end, Moment{e.score().barCount(), 0}) : Moment{range.start.bar + 1, 0};
    // A pedal is for the whole instrument, and stands below it.
    const int staff = pedal ? stavesOfPart(e.score(), range.staff).second : range.staff;
    const auto count = [](const Score& score, int s) { return marksIn(score, {s, {0, 0}, {score.barCount(), 0}}).size(); };
    const size_t before = count(e.score(), staff);
    e.doc.score = withLine(e.score(), staff, range.start, end, pedal ? Mark::Pedal : Mark::Ottava, pedal ? "" : kind);
    const std::string name = pedal ? "pedal" : kind + " line";
    if (count(e.score(), staff) < before)
        return {true, "Removed the " + name + "."};
    return {true, (pedal ? "Added a " : "Added an ") + name + (e.doc.selection ? "." : " to the end of the bar. Select notes first for another length.")};
}

Result setFingerings(Editor& e, const Args& args)
{
    const int staff = e.doc.selection ? e.doc.selection->staff : e.doc.staff;
    auto out = withFingerings(e.score(), staff, e.doc.voice, markedRange(e).start, args.text("text"));
    if (!out)
        return Result::fail("A fingering is a number from 0 to 5, or p, i, m, a or T. Use + for a chord, such as 1+3.");
    e.doc.score = std::move(out->score);
    return {true, out->left ? plural(out->left, "fingering") + " had no note." : ""};
}

std::string trimmed(std::string text)
{
    while (!text.empty() && text.back() == ' ')
        text.pop_back();
    text.erase(0, std::min(text.find_first_not_of(' '), text.size()));
    return text;
}

Result setText(Editor& e, const Args& args)
{
    const Range range = markedRange(e);
    const std::string text = trimmed(args.text("text"));
    const bool there = !textAt(e.score(), range.staff, range.start).empty();
    e.doc.score = withText(e.score(), range.staff, range.start, text);
    return {true, !text.empty() ? "Text for " + e.score().staves[range.staff]->instrument.name + "." : there ? "Removed the text." : ""};
}

Result setBarText(Editor& e, const Args& args)
{
    const int bar = markedRange(e).start.bar;
    BarInfo& info = e.doc.score.barInfo[bar];
    const bool there = !info.text.empty();
    info.text = trimmed(args.text("text"));
    if (info.text.empty())
        info.textLift = 0;
    return {true, !info.text.empty() ? "Text for everybody at " + e.score().barName(bar) + "." : there ? "Removed the text." : ""};
}

Result setGraces(Editor& e, const Args& args)
{
    const Moment at = e.currentMoment();
    const auto graces = gracesFromText(e.score(), e.doc.staff, e.doc.voice, at, args.text("text"));
    if (!graces)
        return Result::fail("Type note names such as D E, F# or D5. Notes joined with + sound together.");
    if (graces->empty() && e.currentEvent()->graces.empty())
        return Result::fail("Type the grace notes that go before this note, such as D E.");
    e.doc.score = withGraces(e.score(), e.doc.staff, e.doc.voice, at, *graces);
    return {true, graces->empty() ? "Removed the grace notes." : graces->size() == 1 ? "Added a grace note." : "Added " + plural(int(graces->size()), "grace note") + "."};
}

Result toggleSlash(Editor& e, const Args&)
{
    const Range range = markedRange(e);
    bool any = false;
    bool all = true;
    const auto each = [&](const std::function<void(Grace&)>& change) {
        return mapNotes(e.score(), range, [&](Event& event, int, Moment) { std::ranges::for_each(event.graces, change); });
    };
    each([&](Grace& grace) {
        any = true;
        all = all && grace.slash;
    });
    if (!any)
        return Result::fail("There are no grace notes here. Add them first.");
    e.doc.score = each([&](Grace& grace) { grace.slash = !all; });
    return {true, all ? "Grace notes without a slash." : "Grace notes with a slash, played as short as possible."};
}

// From the current note to the next change, or over the selection.
Result setClef(Editor& e, const Args& args)
{
    static const std::map<std::string, Clef> known = {
        {"treble", Clef::Treble}, {"bass", Clef::Bass}, {"alto", Clef::Alto}, {"tenor", Clef::Tenor}};
    const auto found = known.find(args.text("clef"));
    const bool remove = args.text("clef").empty();
    if (found == known.end() && !remove)
        return Result::fail("Unknown clef.");
    const auto& s = e.doc.selection;
    // While writing, it is for the notes that come now.
    const Moment at = s ? s->start : e.mode == Mode::Write ? e.doc.cursor : e.currentMoment();
    if (at.bar >= e.score().barCount())
        return Result::fail("The cursor is at the end of the score.");
    const int first = s ? s->staff : e.doc.staff;
    const auto same = [&](int staff) {
        // A guitar keeps the 8 below its treble clef.
        const Clef own = e.score().staves[staff]->instrument.clef;
        return found->second == Clef::Treble && own == Clef::Treble8Below ? own : found->second;
    };
    if (!remove && !s && e.score().clefAt(first, at) == same(first))
        return Result::fail("The staff has a " + found->first + " clef here already.");
    Score out = e.score();
    for (int staff = first; staff <= (s ? s->lastStaff() : first); ++staff)
        out = withClef(out, staff, at, s ? std::optional(s->end) : std::nullopt, remove ? std::nullopt : std::optional(same(staff)));
    e.doc.score = std::move(out);
    if (remove)
        return {true, "Removed the clef changes."};
    return {true, std::string(1, char(found->first[0] - 32)) + found->first.substr(1) + " clef from here on" + (s ? ", up to the end of the selection." : ".")};
}

Result toggleRepeatStart(Editor& e, const Args&)
{
    bool& start = e.doc.score.barInfo[firstBar(e)].repeatStart;
    start = !start;
    return {true, (start ? "The repeat starts at " : "Removed the start of the repeat at ") + e.score().barName(firstBar(e)) + "."};
}

Result toggleRepeatEnd(Editor& e, const Args&)
{
    int& end = e.doc.score.barInfo[lastBar(e)].repeatEnd;
    end = end ? 0 : 2;
    return {true, (end ? "The repeat ends after " : "Removed the end of the repeat after ") + e.score().barName(lastBar(e)) + "."};
}

Result repeatAround(Editor& e, const Args&)
{
    BarInfo& first = e.doc.score.barInfo[firstBar(e)];
    BarInfo& last = e.doc.score.barInfo[lastBar(e)];
    const bool remove = first.repeatStart && last.repeatEnd;
    first.repeatStart = !remove;
    last.repeatEnd = remove ? 0 : std::max(2, last.repeatEnd);
    return {true, (remove ? "Removed the repeat signs around " : "Repeat signs around ") + describeBars(e.score(), firstBar(e), lastBar(e) + 1) + "."};
}

// The end of the repeat that the cursor is in.
int repeatEndFrom(const Editor& e)
{
    const std::vector<BarInfo>& info = e.score().barInfo;
    const auto it = std::find_if(info.begin() + lastBar(e), info.end(), [](const BarInfo& i) { return i.repeatEnd > 0; });
    return it == info.end() ? -1 : int(it - info.begin());
}

Result setTimes(Editor& e, const Args& args)
{
    const int bar = repeatEndFrom(e);
    const auto times = args.number("times");
    if (bar < 0)
        return Result::fail("There is no end of a repeat from here on.");
    if (!times || *times < 2 || *times > 20)
        return Result::fail("Type how often the music is played, from 2 to 20.");
    e.doc.score.barInfo[bar].repeatEnd = *times;
    return {true, "The repeat that ends after " + e.score().barName(bar) + " is played " + std::to_string(*times) + " times."};
}

Result setEnding(Editor& e, const Args& args)
{
    const auto endings = endingsFromText(args.text("text"));
    if (!endings)
        return Result::fail("Type the number of the ending, such as 1, or 1, 2 for both.");
    std::vector<BarInfo>& info = e.doc.score.barInfo;
    const int first = firstBar(e);
    const int last = lastBar(e);
    const std::string bars = describeBars(e.score(), first, last + 1);
    const bool there = std::all_of(info.begin() + first, info.begin() + last + 1, [&](const BarInfo& i) { return i.endings == *endings; });
    for (int bar = first; bar <= last; ++bar)
        info[bar].endings = there ? 0 : *endings;
    if (there || !*endings)
        return {true, "Removed the ending from " + bars + "."};
    // The music goes back after a first ending, and after one that another follows.
    if (*endings & 1 && !info[last].repeatEnd)
        info[last].repeatEnd = 2;
    if (first > 0 && info[first - 1].endings && info[first - 1].endings != *endings && !info[first - 1].repeatEnd)
        info[first - 1].repeatEnd = 2;
    return {true, "Ending " + endingsText(*endings) + " in " + bars + "."};
}

Result toggleSign(Editor& e, const Args& args)
{
    static const std::map<std::string, Sign> known = {{"segno", Segno}, {"coda", Coda}, {"toCoda", ToCoda}, {"fine", Fine}};
    const auto found = known.find(args.text("sign"));
    if (found == known.end())
        return Result::fail("Unknown sign.");
    const Sign sign = found->second;
    const bool atStart = sign == Segno || sign == Coda;
    const int bar = atStart ? firstBar(e) : lastBar(e);
    std::vector<BarInfo>& info = e.doc.score.barInfo;
    const bool there = info[bar].signs & sign;
    // There is only one place to jump to.
    if (atStart && !there)
        std::ranges::for_each(info, [&](BarInfo& i) { i.signs &= ~unsigned(sign); });
    info[bar].signs ^= sign;
    return {true, there ? "Removed the sign." : signText(sign) + (atStart ? " at the start of " : " at the end of ") + e.score().barName(bar) + "."};
}

Result toggleJump(Editor& e, const Args& args)
{
    for (const Jump jump : {Jump::DaCapo, Jump::DaCapoAlFine, Jump::DaCapoAlCoda, Jump::DalSegno, Jump::DalSegnoAlFine, Jump::DalSegnoAlCoda}) {
        if (jumpText(jump) != args.text("text"))
            continue;
        Jump& there = e.doc.score.barInfo[lastBar(e)].jump;
        there = there == jump ? Jump::None : jump;
        const std::string where = " at the end of " + e.score().barName(lastBar(e)) + ".";
        return {true, (there == jump ? "" : "Removed ") + jumpText(jump) + where};
    }
    return Result::fail("Unknown sign.");
}

// From "1" or "1.5", in beats, or "3/8".
std::optional<Fraction> pickupFromText(const std::string& text, const BarInfo& info)
{
    std::string s;
    std::ranges::copy_if(text, std::back_inserter(s), [](char c) { return c != ' '; });
    if (s.empty())
        return Fraction(0);
    const size_t split = s.find_first_of("/.,");
    const auto whole = Args{{"n", s.substr(0, split)}}.number("n");
    if (!whole || *whole < 0 || *whole > 64)
        return std::nullopt;
    if (split == std::string::npos)
        return Fraction(*whole, info.beatUnit);
    const auto rest = Args{{"n", s.substr(split + 1)}}.number("n");
    if (!rest || *rest < 0 || s.size() - split > 4)
        return std::nullopt;
    Fraction out;
    if (s[split] == '/') {
        if (*rest == 0)
            return std::nullopt;
        out = Fraction(*whole, *rest);
    } else {
        int64_t scale = 1;
        for (size_t i = split + 1; i < s.size(); ++i)
            scale *= 10;
        out = (Fraction(*whole) + Fraction(*rest, scale)) * Fraction(1, info.beatUnit);
    }
    return out.isMultipleOf({1, 64}) ? std::optional(out) : std::nullopt;
}

Result setPickup(Editor& e, const Args& args)
{
    const BarInfo& info = e.score().barInfo[0];
    const auto length = pickupFromText(args.text("length"), info);
    if (!length)
        return Result::fail("Type a number of beats, such as 1, or a length such as 3/8.");
    const bool exists = info.pickup;
    if (*length == Fraction(0) && !exists)
        return Result::fail("There is no pickup bar. Type how many beats it gets, such as 1.");
    if (*length >= info.fullLength())
        return Result::fail("A pickup bar is shorter than the other bars.");
    auto out = withPickup(e.score(), *length);
    if (!out)
        return Result::fail("The music in the pickup bar does not fit in that length.");
    const int bars = out->barCount() - e.score().barCount();
    e.doc.score = std::move(*out);
    moveCursor(e, {0, 0});
    if (*length == Fraction(0))
        return {true, bars < 0 ? "Removed the pickup bar." : "The pickup bar is a whole bar now, because it has music."};
    return {true, exists ? "Changed the length of the pickup bar." : "Added a pickup bar at the start."};
}

// Over the selected notes of each voice, or from the current note to the next one.
Result markSlur(Editor& e, const Args&)
{
    Range range = markedRange(e);
    if (!e.doc.selection && e.currentEvent()->slurStart) {
        // Its other end goes too, because nothing leads to it any more.
        e.doc.score = withoutBrokenTies(
            mapNotes(e.score(), range, [](Event& event, int, Moment) { event.slurStart = false; }));
        return {true, "Removed the slur."};
    }
    if (!e.doc.selection) {
        std::optional<Moment> next = nextMoment(e.score(), range.staff, *range.voice, range.start);
        while (next) {
            const Event* event = eventAt(e.score(), range.staff, *range.voice, *next);
            if (event && !event->isRest())
                break;
            next = nextMoment(e.score(), range.staff, *range.voice, *next);
        }
        if (!next)
            return Result::fail("There is no next note to slur to.");
        range.end = advance(e.score(), *next, eventAt(e.score(), range.staff, *range.voice, *next)->length());
    }
    Score out = e.score();
    bool any = false;
    bool remove = true;
    for (bool finding : {true, false}) {
        for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
            for (int voice = 0; voice < maxVoices; ++voice) {
                if (range.voice && *range.voice != voice)
                    continue;
                const Range part{staff, range.start, range.end, 0, voice};
                std::vector<std::pair<Moment, Event>> notes;
                mapNotes(out, part, [&](Event& event, int, Moment at) { notes.push_back({at, event}); });
                if (notes.size() < 2)
                    continue;
                any = true;
                if (finding) {
                    remove = remove && notes.front().second.slurStart && notes.back().second.slurEnd;
                    continue;
                }
                out = mapNotes(out, part, [&](Event& event, int, Moment at) {
                    const bool first = at == notes.front().first;
                    const bool last = at == notes.back().first;
                    event.slurStart = last ? event.slurStart : first && !remove;
                    event.slurEnd = first ? event.slurEnd : last && !remove;
                });
            }
        }
    }
    if (!any)
        return Result::fail("A slur needs at least two notes.");
    e.doc.score = withoutBrokenTies(out);
    return {true, remove ? "Removed the slur." : "Added a slur."};
}

Result markDynamic(Editor& e, const Args& args)
{
    const std::string text = args.text("text");
    if (!text.empty() && text != "sfz" && std::ranges::find(dynamicLevels(), text) == dynamicLevels().end())
        return Result::fail("Unknown dynamic.");
    const Range range = markedRange(e);
    e.doc.score = withDynamic(e.score(), range.staff, range.start, text);
    return {};
}

Result markHairpin(Editor& e, const Args& args)
{
    const Range range = markedRange(e);
    const Moment end = e.doc.selection ? std::min(range.end, Moment{e.score().barCount(), 0}) : Moment{range.start.bar + 1, 0};
    e.doc.score = withHairpin(e.score(), range.staff, range.start, end,
                              args.text("kind") == "crescendo" ? Mark::Crescendo : Mark::Diminuendo);
    return {true, e.doc.selection ? "" : "It goes on to the end of the bar. Select notes first for another length."};
}

Result clearMarks(Editor& e, const Args&)
{
    const Range range = markedRange(e);
    Score out = mapNotes(e.score(), range, [](Event& event, int, Moment) {
        event.articulations = 0;
        event.lifts.clear();
        event.ornamentAbove.reset();
        event.ornamentBelow.reset();
        event.fingering.clear();
        event.fingeringLift = 0;
        event.slurStart = false;
        event.slurEnd = false;
    });
    const int lastBar = std::min(range.end.bar, e.score().barCount() - 1);
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int bar = range.start.bar; bar <= lastBar; ++bar) {
            out = mapMarks(out, staff, bar, [&](std::vector<Mark>& marks) {
                std::erase_if(marks, [&](const Mark& m) {
                    return m.kind != Mark::Chord && m.kind != Mark::Text && Moment{bar, m.at} >= range.start && Moment{bar, m.at} < range.end;
                });
            });
        }
    }
    e.doc.score = std::move(out);
    return {true, "Removed the dynamics, lines, slurs and signs."};
}

Result setLyrics(Editor& e, const Args& args)
{
    const Moment at = markedRange(e).start;
    const std::vector<std::string> syllables = syllablesOf(args.text("text"));
    const int staff = e.doc.selection ? e.doc.selection->staff : e.doc.staff;
    const int verse = args.number("verse").value_or(1) - 1;
    if (verse < 0 || verse >= mostVerses)
        return Result::fail("There is room for " + std::to_string(mostVerses) + " verses.");
    LyricsWritten out = withLyrics(e.score(), staff, e.doc.voice, at, syllables, verse);
    if (!syllables.empty() && out.left == int(syllables.size()))
        return Result::fail("There are no notes from here on to put the lyrics under.");
    e.doc.score = std::move(out.score);
    return {true, out.left ? plural(out.left, "syllable") + " had no note." : ""};
}

Result setChords(Editor& e, const Args& args)
{
    const Range range = markedRange(e);
    auto out = withChords(e.score(), range.staff, range.start, args.text("text"));
    if (!out)
        return Result::fail("A chord symbol starts with a note name, such as Am7, Bb or D/F#.");
    e.doc.score = std::move(*out);
    return {};
}

// The title and the composer, which stand above the score.
auto setHeading(std::string Score::*which, const char* name)
{
    return [which, name](Editor& e, const Args& args) {
        const std::string text = trimmed(args.text("text"));
        e.doc.score.*which = text;
        return Result{true, text.empty() ? std::string("Removed the ") + name + "." : std::string("Changed the ") + name + "."};
    };
}

Result setTempo(Editor& e, const Args& args)
{
    const int bar = markedRange(e).start.bar;
    std::string text = args.text("tempo");
    while (!text.empty() && text.back() == ' ')
        text.pop_back();
    const size_t space = text.find_last_of(' ');
    const auto number = Args{{"n", space == std::string::npos ? text : text.substr(space + 1)}}.number("n");
    if (number)
        text = space == std::string::npos ? "" : text.substr(0, space);
    while (!text.empty() && (text.back() == ' ' || text.back() == '='))
        text.pop_back();
    if (number && (*number < 20 || *number > 400))
        return Result::fail("Type a tempo from 20 to 400.");
    BarInfo& info = e.doc.score.barInfo[bar];
    if (!number && text.empty()) {
        if (bar == 0)
            return Result::fail("Type a tempo, such as 120 or Allegro 120.");
        info.tempo = 0;
        info.tempoText.clear();
        info.tempoLift = 0;
        return {true, "Removed the tempo of " + e.score().barName(bar) + "."};
    }
    info.tempo = number ? *number : e.score().tempoAt(bar);
    info.tempoText = text;
    return {true, "The tempo starts at " + e.score().barName(bar) + "."};
}

Result toggleRehearsalMark(Editor& e, const Args&)
{
    const int bar = markedRange(e).start.bar;
    bool& mark = e.doc.score.barInfo[bar].rehearsal;
    mark = !mark;
    e.doc.score.barInfo[bar].rehearsalLift = 0;
    return {true, mark ? "Rehearsal mark " + e.score().rehearsalMark(bar) + "." : "Removed the rehearsal mark."};
}

constexpr std::pair<MarkRef::Kind, const char*> markKinds[] = {
    {MarkRef::Dynamic, "dynamic"}, {MarkRef::Hairpin, "hairpin"}, {MarkRef::Chord, "chord"}, {MarkRef::Lyric, "lyric"},
    {MarkRef::Sign, "sign"}, {MarkRef::Tempo, "tempo"}, {MarkRef::Rehearsal, "rehearsal"},
    {MarkRef::Ottava, "ottava"}, {MarkRef::Pedal, "pedal"}, {MarkRef::Text, "text"}, {MarkRef::Fingering, "fingering"}, {MarkRef::BarText, "barText"}};

// A moment as `bar` and `offset`, or with another name in front of those.
std::optional<Moment> momentArg(const Args& args, const std::string& bar, const std::string& offset)
{
    const std::string text = args.text(offset);
    const size_t slash = text.find('/');
    const auto number = args.number(bar);
    if (!number || slash == std::string::npos)
        return std::nullopt;
    const auto num = Args{{"n", text.substr(0, slash)}}.number("n");
    const auto den = Args{{"n", text.substr(slash + 1)}}.number("n");
    if (!num || !den || *num < 0 || *den < 1)
        return std::nullopt;
    return Moment{*number, {*num, *den}};
}

std::optional<MarkRef> markArg(const Editor& e, const Args& args)
{
    const std::string kind = args.text("kind");
    const auto known = std::ranges::find_if(markKinds, [&](const auto& k) { return k.second == kind; });
    const auto at = momentArg(args, "bar", "offset");
    if (known == std::end(markKinds) || !at)
        return std::nullopt;
    const MarkRef mark{known->first, args.number("staff").value_or(0), args.number("voice").value_or(0), *at, unsigned(args.number("sign").value_or(0))};
    return markExists(e.score(), mark) ? std::optional(mark) : std::nullopt;
}

const char* const noSuchMark = "That marking is not in the score.";

std::string noMark(const Editor& e)
{
    return e.doc.mark ? "" : "Choose a marking first.";
}

// Chooses a marking, and goes to where it belongs.
void chooseMark(Editor& e, const MarkRef& mark)
{
    if (!mark.forEverybody())
        e.doc.staff = mark.staff;
    if (mark.kind == MarkRef::Lyric || mark.kind == MarkRef::Sign || mark.kind == MarkRef::Fingering)
        e.doc.voice = mark.voice;
    Moment at = mark.at;
    eventAt(e.score(), e.doc.staff, e.doc.voice, at, &at.offset);
    moveCursor(e, at);
    e.doc.mark = mark;
}

Result selectMark(Editor& e, const Args& args)
{
    const auto mark = markArg(e, args);
    if (!mark)
        return Result::fail(noSuchMark);
    chooseMark(e, *mark);
    return {true, describeMark(e.score(), *mark) + ". Arrows move it, Delete removes it, Esc lets go of it."};
}

// From the chosen marking to the one after or before it on this staff, or else to the first one from the cursor on.
Result nextMark(Editor& e, const Args& args)
{
    const bool forward = args.number("by").value_or(1) > 0;
    std::vector<MarkRef> all = marksIn(e.score(), {e.doc.staff, {0, 0}, {e.score().barCount(), 0}});
    if (!forward)
        std::ranges::reverse(all);
    const Moment here = e.currentMoment();
    auto found = all.end();
    if (e.doc.mark) {
        found = std::ranges::find(all, *e.doc.mark);
        found += found == all.end() ? 0 : 1;
    } else {
        // What stands between this note and the next one belongs here too.
        found = std::ranges::find_if(all, [&](const MarkRef& m) { return forward ? m.at >= here : m.at <= here; });
    }
    if (found == all.end())
        return Result::fail(all.empty() ? "There are no markings on this staff." : forward ? "There are no more markings on this staff." : "There are no markings before this one.");
    const MarkRef mark = *found;
    return selectMark(e, markArgs(mark));
}

// Up and down in small steps.
Result nudgeMark(Editor& e, const Args& args)
{
    if (!e.doc.mark->hasHeight())
        return Result::fail("This sign stays at its note. Left and right move it to another one.");
    const int now = liftOf(e.score(), *e.doc.mark);
    const int lift = std::clamp(now + args.number("by").value_or(1), -mostLift, mostLift);
    if (lift == now)
        return Result::fail("That is as far as it can go.");
    e.doc.score = withLift(e.score(), *e.doc.mark, lift);
    return {true, describeMark(e.score(), *e.doc.mark) + ", " + describeLift(lift) + "."};
}

// To the next note or the one before.
Result shiftMark(Editor& e, const Args& args)
{
    const bool forward = args.number("by").value_or(1) > 0;
    MarkRef mark = *e.doc.mark;
    const auto to = nextPlace(e.score(), mark, e.doc.voice, forward);
    if (!to)
        return Result::fail(std::string("It cannot go further ") + (forward ? "forward." : "back."));
    e.doc.score = withMarkMoved(e.score(), mark, *to);
    mark.at = *to;
    chooseMark(e, mark);
    return {true, describeMark(e.score(), mark) + " in " + e.score().barName(to->bar) + "."};
}

Result removeMark(Editor& e, const Args&)
{
    const MarkRef mark = *e.doc.mark;
    if (mark.kind == MarkRef::Tempo && mark.at.bar == 0)
        return Result::fail("The first bar always has a tempo.");
    const std::string name = describeMark(e.score(), mark);
    e.doc.score = withoutMark(e.score(), mark);
    e.doc.mark.reset();
    return {true, "Removed: " + name + "."};
}

// To a note and a height, as with the mouse.
Result placeMark(Editor& e, const Args& args)
{
    auto mark = markArg(e, args);
    const auto to = momentArg(args, "toBar", "toOffset");
    if (!mark)
        return Result::fail(noSuchMark);
    if (!to || !canMoveMark(e.score(), *mark, *to))
        return Result::fail("It cannot go there.");
    e.doc.score = withMarkMoved(e.score(), *mark, *to);
    mark->at = *to;
    const int lift = std::clamp(args.number("lift").value_or(0), -mostLift, mostLift);
    e.doc.score = withLift(e.score(), *mark, lift);
    chooseMark(e, *mark);
    return {true, describeMark(e.score(), *mark) + ", " + describeLift(lift) + "."};
}

// The chosen marking, or all those in the selection or on the current note.
Result resetMarks(Editor& e, const Args&)
{
    const std::vector<MarkRef> marks = e.doc.mark ? std::vector{*e.doc.mark} : marksIn(e.score(), markedRange(e));
    Score out = e.score();
    int moved = 0;
    for (const MarkRef& mark : marks) {
        if (liftOf(out, mark) == 0)
            continue;
        out = withLift(out, mark, 0);
        ++moved;
    }
    if (moved == 0)
        return Result::fail(marks.empty() ? "There are no markings here." : "Everything here is at its standard height already.");
    e.doc.score = std::move(out);
    return {true, moved == 1 ? "The marking is back at its standard height." : std::to_string(moved) + " markings are back at their standard height."};
}

// After staves came or went, the cursor goes to one that exists.
void goToStaff(Editor& e, int staff)
{
    const int bar = std::min(e.currentMoment().bar, e.score().barCount() - 1);
    e.doc.staff = std::clamp(staff, 0, e.score().staffCount() - 1);
    e.doc.voice = 0;
    Fraction start;
    eventAt(e.score(), e.doc.staff, 0, {bar, e.currentMoment().offset}, &start);
    e.doc.slurNext = false;
    e.doc.slurFrom.reset();
    moveCursor(e, {bar, start});
}

Result addInstrument(Editor& e, const Args& args)
{
    const Instrument* chosen = instrumentById(args.text("id"));
    const std::vector<Instrument> found = findInstruments(args.text("name"));
    if (!chosen && (found.empty() || args.text("name").empty()))
        return Result::fail("No instrument matches \"" + args.text("name") + "\".");
    const Instrument instrument = chosen ? *chosen : found.front();
    const int below = stavesOfPart(e.score(), e.doc.staff).second;
    e.doc.score = withInstrument(e.score(), e.doc.staff, instrument);
    goToStaff(e, below + 1);
    return {true, "Added " + e.score().staves[e.doc.staff]->instrument.name + "."};
}

Result removeInstrument(Editor& e, const Args&)
{
    const std::string name = e.score().staves[e.doc.staff]->instrument.name;
    const int first = stavesOfPart(e.score(), e.doc.staff).first;
    e.doc.score = withoutInstrument(e.score(), e.doc.staff);
    goToStaff(e, first);
    return {true, "Removed " + name + " with its music. Undo brings it back."};
}

std::string onlyInstrument(const Editor& e)
{
    const auto [first, last] = stavesOfPart(e.score(), e.doc.staff);
    return last - first + 1 == e.score().staffCount() ? "It is the only instrument." : "";
}

Result moveInstrument(Editor& e, const Args& args)
{
    const Id staff = e.score().staves[e.doc.staff]->id;
    Score moved = withInstrumentMoved(e.score(), e.doc.staff, args.number("by").value_or(1));
    const auto at = std::ranges::find_if(moved.staves, [&](const StaffPtr& s) { return s->id == staff; });
    const int to = int(at - moved.staves.begin());
    if (to == e.doc.staff)
        return Result::fail("There are no more instruments in that direction.");
    e.doc.score = std::move(moved);
    e.doc.staff = to;
    e.doc.selection.reset();
    e.anchor.reset();
    return {true, "Moved " + e.score().staves[to]->instrument.name + "."};
}

Result toggleConcertPitch(Editor& e, const Args&)
{
    e.doc.score.concertPitch = !e.score().concertPitch;
    return {true, e.score().concertPitch ? "Concert pitch: every instrument is shown as it sounds."
                                         : "Transposing instruments are shown as they are written."};
}

Result nextOutOfRange(Editor& e, const Args&)
{
    const Score& score = e.score();
    const Moment here = e.currentMoment();
    // Through this staff from here, through the others, and back to the start of this one.
    for (int i = 0; i <= score.staffCount(); ++i) {
        const int staff = (e.doc.staff + i) % score.staffCount();
        const Instrument& instrument = score.staves[staff]->instrument;
        std::optional<std::pair<Moment, int>> found;
        mapNotes(score, {staff, {0, 0}, {score.barCount(), 0}}, [&](Event& event, int voice, Moment at) {
            const bool wanted = i > 0 || std::pair(at, voice) > std::pair(here, e.doc.voice);
            const bool outside = std::ranges::any_of(event.notes, [&](const Note& n) { return !instrument.canPlay(n.pitch()); });
            if (wanted && outside && (!found || std::pair(at, voice) < *found))
                found = std::pair(at, voice);
        });
        if (found) {
            if (e.mode == Mode::Write)
                leaveWriteMode(e);
            e.doc.staff = staff;
            e.doc.voice = found->second;
            moveCursor(e, found->first);
            return {};
        }
    }
    return {true, "Every note is within the range of its instrument."};
}

Result setInputDuration(Editor& e, const Args& args)
{
    const auto duration = durationArg(args);
    if (!duration)
        return Result::fail("Unknown note value.");
    e.inputDuration = *duration;
    return {};
}

Result toggleInputDot(Editor& e, const Args&)
{
    cycleDots(e.inputDuration);
    return {};
}

Result setInputAccidental(Editor& e, const Args& args)
{
    const int alter = args.number("alter").value_or(0);
    // The same key again makes it double, and then takes it away.
    if (e.inputAccidental == alter && alter != 0)
        e.inputAccidental = 2 * alter;
    else if (e.inputAccidental == 2 * alter)
        e.inputAccidental.reset();
    else
        e.inputAccidental = alter;
    return {};
}

Result togglePlayback(Editor& e, const Args&)
{
    if (!e.transport)
        return Result::fail("Playback is not available.");
    if (e.transport->isPlaying()) {
        e.transport->stop();
        return {};
    }
    Moment from = e.doc.selection ? e.doc.selection->start : e.currentMoment();
    if (e.mode == Mode::Write)
        from = {std::min(from.bar, e.score().barCount() - 1), 0};
    const std::string error = e.transport->play(e.score(), from);
    return error.empty() ? Result{} : Result::fail(error);
}

Result rewind(Editor& e, const Args&)
{
    const bool playing = e.transport && e.transport->isPlaying();
    if (playing)
        e.transport->stop();
    moveCursor(e, {0, 0});
    if (!playing)
        return {};
    const std::string error = e.transport->play(e.score(), {0, 0});
    return error.empty() ? Result{} : Result::fail(error);
}

// A step undone in edit mode may have been made in write mode, where the cursor can sit after the last note.
Result restore(Editor& e, bool ok)
{
    e.anchor.reset();
    if (ok && e.mode == Mode::Edit) {
        if (e.doc.lastEntered)
            e.doc.cursor = *e.doc.lastEntered;
        e.doc.lastEntered.reset();
        if (e.doc.cursor.bar >= e.score().barCount())
            e.doc.cursor = {e.score().barCount() - 1, 0};
        Fraction start;
        eventAt(e.score(), e.doc.staff, e.doc.voice, e.doc.cursor, &start);
        e.doc.cursor.offset = start;
    }
    return {};
}

auto fileCommand(void (FileActions::*action)())
{
    return [action](Editor& e, const Args&) {
        if (!e.files)
            return Result::fail("Files are not available.");
        (e.files->*action)();
        return Result{};
    };
}

auto windowCommand(void (WindowActions::*action)())
{
    return [action](Editor& e, const Args&) {
        if (!e.window)
            return Result::fail("There is no window.");
        (e.window->*action)();
        return Result{};
    };
}

auto windowCommand(void (WindowActions::*action)(int))
{
    return [action](Editor& e, const Args& args) {
        if (!e.window)
            return Result::fail("There is no window.");
        (e.window->*action)(args.number("by").value_or(1));
        return Result{};
    };
}

Result chooseTheme(Editor& e, const Args& args)
{
    if (!e.window)
        return Result::fail("There is no window.");
    e.window->chooseTheme(args.text("name"));
    return {};
}

std::string notWriteMode(const Editor& e)
{
    return e.mode == Mode::Write ? "" : "This works in write mode only.";
}

// Remembers how much music was selected, so that the same amount can be used elsewhere.
Args repeatableArgs(const Editor& e, const Command& command, Args args)
{
    const auto& selection = e.doc.selection;
    if (!command.needsRange || args.has("target") || !selection)
        return args;
    if (selection->start.offset == Fraction(0) && selection->end.offset == Fraction(0)) {
        args.set("target", "bar");
        args.set("count", std::to_string(selection->end.bar - selection->start.bar));
        return args;
    }
    int notes = 0;
    for (std::optional<Moment> at = selection->start; at && *at < selection->end; ++notes)
        at = nextMoment(e.score(), selection->staff, e.doc.voice, *at);
    args.set("target", "note");
    args.set("count", std::to_string(std::max(1, notes)));
    return args;
}

std::string noEvent(const Editor& e)
{
    return e.currentEvent() ? "" : "This bar is empty.";
}

} // namespace

std::string Args::text(const std::string& name) const
{
    const auto it = m_values.find(name);
    return it == m_values.end() ? std::string() : it->second;
}

std::optional<int> Args::number(const std::string& name) const
{
    std::string s = text(name);
    while (!s.empty() && s.front() == ' ')
        s.erase(s.begin());
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    if (!s.empty() && s.front() == '+')
        s.erase(s.begin());
    int value = 0;
    const auto [end, error] = std::from_chars(s.data(), s.data() + s.size(), value);
    if (s.empty() || error != std::errc() || end != s.data() + s.size())
        return std::nullopt;
    return value;
}

CommandRegistry::CommandRegistry()
{
    using K = CommandKind;
    using P = PromptKind;
    const auto noUndo = [](const Editor& e) { return std::string(e.canUndo() ? "" : "Nothing to undo."); };
    const auto noRedo = [](const Editor& e) { return std::string(e.canRedo() ? "" : "Nothing to redo."); };

    m_commands = {
        {"mode.write", "Write mode", K::Navigate, enterWriteMode},
        {"mode.edit", "Edit mode", K::Navigate, enterEditMode},

        {"cursor.note", "Move by note", K::Navigate, moveByNote},
        {"cursor.bar", "Move by bar", K::Navigate, moveByBar},
        {"cursor.staff", "Move by staff", K::Navigate, moveByStaff},
        {"cursor.place", "Move to a place", K::Navigate, placeCursor},
        {"select.start", "Select", K::Navigate, selectMode},
        {"voice.set", "Voice", K::Navigate, setVoice},
        {"select.all", "Select everything", K::Navigate, selectAll},
        {"select.voice", "Select one voice or all", K::Navigate, selectVoice, false, P::None, "",
         [](const Editor& e) { return std::string(e.doc.selection ? "" : "Nothing is selected."); }},
        {"range.next", "Next note out of range", K::Navigate, nextOutOfRange},
        {"cursor.goto", "Go to", K::Navigate, goTo, false, P::GoTo, "bar"},

        {"input.duration", "Set the length of the next notes", K::Navigate, setInputDuration},
        {"input.dot", "Dot the next notes", K::Navigate, toggleInputDot},
        {"input.triplet", "Triplets", K::Navigate, toggleInputTriplet, false, P::None, "", notWriteMode},
        {"input.accidental", "Accidental for the next note", K::Navigate, setInputAccidental},

        {"note.enter", "Enter note", K::Edit, enterNote, false, P::None, "", notWriteMode},
        {"note.rest", "Enter rest", K::Edit, [](Editor& e, const Args&) { return writeAtCursor(e, {}); },
         false, P::None, "", notWriteMode},
        {"note.chord", "Add note to chord", K::Edit, addNoteToChord, false, P::None, "", noNote},
        {"note.move", "Move note up or down", K::Edit, moveNote, false, P::None, "", noNoteOrSelection},
        {"note.tie", "Tie to the next note", K::Edit, toggleNoteTie, false, P::None, "", noNote},
        {"note.enterTied", "Same note again, tied", K::Edit, writeTied, false, P::None, "", notWriteMode},
        {"note.place", "Write a note at a place", K::Edit, placeNote, false, P::None, "", notWriteMode},
        {"note.duration", "Change note length", K::Edit, setNoteDuration, false, P::None, "", noEvent},
        {"note.dot", "Add or remove dot", K::Edit, toggleNoteDot, false, P::None, "", noEvent},
        {"note.accidental", "Change accidental", K::Edit, setNoteAccidental, false, P::None, "", noNote},
        {"note.triplet", "Make or undo a triplet", K::Edit, toggleNoteTriplet, false, P::None, "", noEvent},
        {"note.slur", "Start or end a slur", K::Edit, writeSlur, false, P::None, "", notWriteMode},
        {"note.makeRest", "Turn note into rest", K::Edit, makeRest, false, P::None, "", noNote},

        {"music.copy", "Copy", K::Navigate, copyMusic, true},
        {"music.cut", "Cut", K::Edit, cutMusic, true},
        {"music.paste", "Paste", K::Edit, pasteMusic},
        {"music.delete", "Delete", K::Edit, deleteMusic, true},
        {"bars.insert", "Insert bars", K::Edit, insertEmptyBars},
        {"bars.append", "Add a bar at the end", K::Edit, appendBar},
        {"bars.remove", "Remove bars", K::Edit, removeWholeBars, true},
        {"key.set", "Key signature", K::Edit, setKey, false, P::Key, "key"},
        {"time.set", "Time signature", K::Edit, setTime, false, P::Time, "time"},

        {"mark.articulation", "Articulation", K::Edit, markSign("sign"), false, P::None, "", noNoteInRange},
        {"mark.ornament", "Ornament", K::Edit, markSign("ornament"), false, P::None, "", noNoteInRange},
        {"ornament.accidental", "Accidental on an ornament", K::Edit, markOrnamentAccidental, false, P::None, "", noNoteInRange},
        {"mark.line", "8va line or pedal", K::Edit, markLine, false, P::None, "", noPlace},
        {"fingering.set", "Fingering", K::Edit, setFingerings, false, P::Fingering, "text", noNoteInRange},
        {"text.set", "Text above this staff", K::Edit, setText, false, P::Text, "text", noPlace},
        {"text.all", "Text for everybody", K::Edit, setBarText, false, P::BarText, "text", noPlace},
        {"grace.set", "Grace notes", K::Edit, setGraces, false, P::Graces, "text", noNote},
        {"grace.slash", "Slash through grace notes", K::Edit, toggleSlash, false, P::None, "", noNoteInRange},
        {"clef.set", "Clef", K::Edit, setClef},
        {"repeat.start", "Start of a repeat", K::Edit, toggleRepeatStart, false, P::None, "", noPlace},
        {"repeat.end", "End of a repeat", K::Edit, toggleRepeatEnd, false, P::None, "", noPlace},
        {"repeat.around", "Repeat signs around the selection", K::Edit, repeatAround, false, P::None, "", noPlace},
        {"repeat.times", "How often a repeat is played", K::Edit, setTimes, false, P::Times, "times",
         [](const Editor& e) { return std::string(repeatEndFrom(e) < 0 ? "There is no end of a repeat from here on." : ""); }},
        {"ending.set", "Ending", K::Edit, setEnding, false, P::None, "", noPlace},
        {"ending.ask", "Ending", K::Edit, setEnding, false, P::Ending, "text", noPlace},
        {"sign.toggle", "Segno, coda or fine", K::Edit, toggleSign, false, P::None, "", noPlace},
        {"jump.toggle", "D.C. or D.S.", K::Edit, toggleJump, false, P::None, "", noPlace},
        {"pickup.set", "Pickup bar", K::Edit, setPickup, false, P::Pickup, "length"},
        {"mark.slur", "Slur", K::Edit, markSlur, false, P::None, "", noNoteInRange},
        {"mark.dynamic", "Dynamic", K::Edit, markDynamic, false, P::None, "", noPlace},
        {"mark.hairpin", "Crescendo or diminuendo", K::Edit, markHairpin, false, P::None, "", noPlace},
        {"mark.next", "Choose a marking", K::Navigate, nextMark, false, P::None, "", noPlace},
        {"mark.select", "Choose the marking at a place", K::Navigate, selectMark},
        {"mark.place", "Move a marking to a place", K::Edit, placeMark},
        {"mark.nudge", "Move the marking up or down", K::Edit, nudgeMark, false, P::None, "", noMark},
        {"mark.shift", "Move the marking to another note", K::Edit, shiftMark, false, P::None, "", noMark},
        {"mark.remove", "Remove the marking", K::Edit, removeMark, false, P::None, "", noMark},
        {"mark.reset", "Put markings back", K::Edit, resetMarks, false, P::None, "", noPlace},
        {"mark.clear", "Remove markings", K::Edit, clearMarks, false, P::None, "", noPlace},
        {"lyrics.set", "Lyrics", K::Edit, setLyrics, false, P::Lyrics, "text", noNoteInRange},
        {"chords.set", "Chord symbols", K::Edit, setChords, false, P::Chords, "text", noPlace},
        {"tempo.set", "Tempo", K::Edit, setTempo, false, P::Tempo, "tempo", noPlace},
        {"title.set", "Title", K::Edit, setHeading(&Score::title, "title"), false, P::Title, "text"},
        {"composer.set", "Composer", K::Edit, setHeading(&Score::composer, "composer"), false, P::Composer, "text"},
        {"rehearsal.toggle", "Rehearsal mark", K::Edit, toggleRehearsalMark, false, P::None, "", noPlace},
        {"instrument.add", "Add an instrument", K::Edit, addInstrument, false, P::Instrument, "name"},
        {"instrument.remove", "Remove the instrument", K::Edit, removeInstrument, false, P::None, "", onlyInstrument},
        {"instrument.move", "Move the instrument", K::Edit, moveInstrument, false, P::None, "", onlyInstrument},
        {"view.concertPitch", "Concert pitch", K::Edit, toggleConcertPitch},

        {"music.repeat", "Repeat music", K::Edit, repeatMusic, true},
        {"music.send", "Send to instrument", K::Edit, sendMusic, true, P::SendTo, "to",
         [](const Editor& e) { return std::string(e.score().staffCount() > 1 ? "" : "There is no other instrument."); }},
        {"music.transpose", "Transpose", K::Edit, transposeMusic, true, P::Transpose, "interval"},

        {"edit.undo", "Undo", K::App, [](Editor& e, const Args&) { return restore(e, e.undo()); },
         false, P::None, "", noUndo},
        {"edit.redo", "Redo", K::App, [](Editor& e, const Args&) { return restore(e, e.redo()); },
         false, P::None, "", noRedo},
        {"edit.again", "Repeat last action", K::App, [this](Editor& e, const Args&) { return repeatLast(e); }},
        {"file.new", "New score", K::App, fileCommand(&FileActions::newScore)},
        {"file.open", "Open", K::App, fileCommand(&FileActions::open)},
        {"file.save", "Save", K::App, fileCommand(&FileActions::save)},
        {"file.saveAs", "Save as", K::App, fileCommand(&FileActions::saveAs)},
        {"file.export", "Export as MusicXML", K::App, fileCommand(&FileActions::exportMusicXml)},
        {"file.print", "Print and PDF", K::App, fileCommand(&FileActions::print)},
        {"file.close", "Close the score", K::App, fileCommand(&FileActions::closeScore)},
        {"file.turn", "Next open score", K::App, [](Editor& e, const Args& args) {
             if (!e.files)
                 return Result::fail("Files are not available.");
             e.files->turnScore(args.number("by").value_or(1));
             return Result{};
         }},
        {"app.palette", "Search all commands", K::App, windowCommand(&WindowActions::showPalette)},
        {"app.keys", "Change keys", K::App, windowCommand(&WindowActions::showKeys)},
        {"app.cheatSheet", "Cheat sheet", K::App, windowCommand(&WindowActions::showCheatSheet)},
        {"app.preferences", "Preferences", K::App, windowCommand(&WindowActions::showPreferences)},
        {"app.news", "What's new", K::App, windowCommand(&WindowActions::showNews)},
        {"app.keypad", "Show or hide the Keypad", K::App, windowCommand(&WindowActions::toggleKeypad)},
        {"app.keypadPage", "Turn the Keypad page", K::App, windowCommand(&WindowActions::turnKeypad)},
        {"view.zoom", "Zoom", K::App, windowCommand(&WindowActions::zoom)},
        {"view.size", "Size of the interface", K::App, windowCommand(&WindowActions::resizeInterface)},
        {"view.contrast", "High contrast", K::App, windowCommand(&WindowActions::toggleContrast)},
        {"view.theme", "Theme", K::App, chooseTheme},
        {"view.paper", "White or dark score paper", K::App, windowCommand(&WindowActions::togglePaper)},
        {"app.menu", "Open the menu bar", K::App, windowCommand(&WindowActions::openMenu)},
        {"app.keypadMove", "Move the Keypad to another corner", K::App, windowCommand(&WindowActions::moveKeypad)},
        {"play.toggle", "Play or stop", K::App, togglePlayback},
        {"play.rewind", "Go to the start", K::Navigate, rewind},
    };
}

const Command* CommandRegistry::find(std::string_view id) const
{
    const auto it = std::ranges::find(m_commands, id, &Command::id);
    return it == m_commands.end() ? nullptr : &*it;
}

namespace {
// After an edit, what the cursor and the selection were on can start earlier or be gone.
void settle(Editor& e)
{
    const Moment end{e.score().barCount(), 0};
    if (e.mode == Mode::Edit && e.doc.cursor < end)
        e.doc.cursor = currentStart(e);
    std::optional<Range>& selection = e.doc.selection;
    if (selection && (selection->start >= end || selection->lastStaff() >= e.score().staffCount())) {
        selection.reset();
        e.anchor.reset();
    } else if (selection) {
        selection->end = std::min(selection->end, end);
    }
    if (e.anchor && (e.anchor->at >= end || e.anchor->staff >= e.score().staffCount()))
        e.anchor.reset();
}
}

const Command* CommandRegistry::forMark(const Editor& editor, std::string_view id, Args& args) const
{
    if (!editor.doc.mark || args.has("target"))
        return nullptr;
    if (id == "note.move") {
        const int steps = args.number("steps").value_or(args.number("semitones").value_or(0));
        // With the keys for an octave it goes two spaces.
        args = {{"by", std::to_string(std::abs(steps) >= 7 ? (steps > 0 ? 4 : -4) : steps)}};
        return find("mark.nudge");
    }
    if (const MarkRef& mark = *editor.doc.mark; id == "note.accidental" && mark.kind == MarkRef::Sign && mark.sign & ornaments)
        return find("ornament.accidental");
    if (id == "cursor.note" && !args.has("extend"))
        return find("mark.shift");
    if (id == "music.delete" && args.has("else")) {
        args = {};
        return find("mark.remove");
    }
    return nullptr;
}

Result CommandRegistry::execute(Editor& editor, std::string_view id, const Args& args) const
{
    if (Args changed = args; const Command* other = forMark(editor, id, changed))
        return execute(editor, other->id, changed);
    const Command* command = find(id);
    if (!command)
        return Result::fail("Unknown command: " + std::string(id));
    if (command->unavailable) {
        if (std::string reason = command->unavailable(editor); !reason.empty())
            return Result::fail(std::move(reason));
    }
    // Anything else lets go of the marking. The view and playback leave it alone.
    const auto letGo = [&] {
        static constexpr std::string_view about[] = {"mark.next", "mark.select", "mark.place", "mark.nudge", "mark.shift", "mark.reset",
                                                     "ornament.accidental"};
        if (command->kind != CommandKind::App && std::ranges::find(about, id) == std::end(about))
            editor.doc.mark.reset();
        else if (editor.doc.mark && !markExists(editor.score(), *editor.doc.mark))
            editor.doc.mark.reset();
    };
    if (command->kind != CommandKind::Edit) {
        const Result result = command->run(editor, args);
        letGo();
        return result;
    }

    Document before = editor.doc;
    std::optional<RepeatableEdit> edit;
    if (editor.mode == Mode::Edit)
        edit = RepeatableEdit{command->id, repeatableArgs(editor, *command, args).all()};
    Result result = command->run(editor, args);
    if (!result.ok) {
        editor.doc = std::move(before);
        return result;
    }
    editor.pushUndo(std::move(before));
    if (edit && id != "mark.place") // that is about one marking only
        editor.lastEdit = std::move(edit);
    letGo();
    settle(editor);
    // The selection is finished, but stays for the next command.
    if (editor.anchor)
        editor.anchor->keep = false;
    return result;
}

Result CommandRegistry::repeatLast(Editor& editor) const
{
    if (!editor.lastEdit)
        return Result::fail("There is no action to repeat yet.");
    const RepeatableEdit last = *editor.lastEdit;
    Args args(last.args);
    if (editor.doc.selection && find(last.command)->needsRange) {
        args.remove("target");
        args.remove("count");
    }
    const Result result = execute(editor, last.command, args);
    editor.lastEdit = last;
    return result;
}

Args markArgs(const MarkRef& mark)
{
    return {{"kind", std::ranges::find(markKinds, mark.kind, [](const auto& k) { return k.first; })->second},
            {"staff", std::to_string(mark.staff)},
            {"voice", std::to_string(mark.voice)},
            {"bar", std::to_string(mark.at.bar)},
            {"offset", std::to_string(mark.at.offset.num()) + "/" + std::to_string(mark.at.offset.den())},
            {"sign", std::to_string(mark.sign)}};
}

std::vector<int> sendTargets(const Editor& editor, const std::string& filter)
{
    std::vector<int> out = stavesNamed(editor.score(), filter);
    std::erase(out, editor.doc.selection ? editor.doc.selection->staff : editor.doc.staff);
    return out;
}

Range rangeForMarks(const Editor& editor) { return markedRange(editor); }

std::string promptStart(const Editor& editor, PromptKind kind)
{
    const Moment at = editor.currentMoment();
    const Score& score = editor.score();
    if (kind == PromptKind::Title)
        return score.title;
    if (kind == PromptKind::Composer)
        return score.composer;
    if (at.bar >= score.barCount() && kind != PromptKind::Pickup)
        return {};
    if (kind == PromptKind::Text)
        return textAt(score, markedRange(editor).staff, markedRange(editor).start);
    if (kind == PromptKind::BarText)
        return score.barInfo[markedRange(editor).start.bar].text;
    if (kind == PromptKind::Graces)
        return gracesAt(score, editor.doc.staff, editor.doc.voice, at);
    if (kind == PromptKind::Ending)
        return endingsText(score.barInfo[firstBar(editor)].endings);
    if (kind == PromptKind::Times && repeatEndFrom(editor) >= 0)
        return std::to_string(score.barInfo[repeatEndFrom(editor)].repeatEnd);
    if (const BarInfo& first = score.barInfo[0]; kind == PromptKind::Pickup && first.pickup) {
        const Fraction beats = first.length() * Fraction(first.beatUnit);
        const Fraction length = first.length();
        return beats.den() == 1 ? std::to_string(beats.num()) : std::to_string(length.num()) + "/" + std::to_string(length.den());
    }
    if (kind == PromptKind::Tempo && score.barInfo[markedRange(editor).start.bar].tempo > 0) {
        const BarInfo& info = score.barInfo[markedRange(editor).start.bar];
        return (info.tempoText.empty() ? "" : info.tempoText + " ") + std::to_string(std::lround(info.tempo));
    }
    return {};
}

} // namespace toccata
