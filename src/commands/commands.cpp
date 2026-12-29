#include "commands/commands.h"

#include "model/edit.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>
#include <functional>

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
        return {Range{e.doc.staff, cursor, end}, ""};
    }
    return {std::nullopt, "Unknown target: " + target};
}

std::string describeLength(const Score& score, const Range& range)
{
    if (range.start.offset == Fraction(0) && range.end.offset == Fraction(0))
        return plural(range.end.bar - range.start.bar, "bar");
    return plural(int((distance(score, range.start, range.end) * Fraction(4)).toDouble() + 0.5), "beat");
}

// The staff position that a new note's octave is measured from.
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
            return event->notes.front().pitch().diatonic();
        at = previousMoment(score, staff, e.doc.voice, *at);
    }
    const Instrument& instrument = score.staves[staff]->instrument;
    return instrument.soundingPosition(middleLine(instrument.clef));
}

// A scale has seven steps, so exactly one octave is nearest: at most three steps away.
int nearestOctave(int reference, int step)
{
    int up = Pitch::stepOf(step - reference);
    return reference + (up > 3 ? up - 7 : up);
}

void moveCursor(Editor& e, Moment to)
{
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
        return std::pair(Moment{at.bar, start}, advance(score, {at.bar, start}, event->duration.length()));
    };
    const auto a = ends(anchor.staff, anchor.at);
    const auto b = ends(e.doc.staff, e.doc.cursor);
    const auto [top, bottom] = std::minmax(anchor.staff, e.doc.staff);
    e.doc.selection = Range{top, std::min(a.first, b.first), std::max(a.second, b.second), bottom - top};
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

Result selectMode(Editor& e, const Args&)
{
    if (e.mode == Mode::Write) {
        e.doc.cursor = e.currentMoment();
        e.mode = Mode::Edit;
        e.inputAccidental.reset();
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
    const Fraction length = e.inputDuration.length();
    e.doc.score = writeEvent(e.score(), e.doc.staff, e.doc.voice, at, length, notes);
    e.doc.lastEntered = at;
    e.doc.cursor = advance(e.score(), at, length);
    e.doc.selection.reset();
    return {};
}

Result enterNote(Editor& e, const Args& args)
{
    const auto step = stepArg(args);
    if (!step)
        return Result::fail("Unknown note name.");
    const int position = nearestOctave(referencePosition(e), *step);
    const int alter = e.inputAccidental.value_or(alterInForce(e.score(), e.doc.staff, e.doc.cursor, position));
    const Pitch pitch = Pitch::fromDiatonic(position, alter);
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
    const int top = e.currentEvent()->notes.back().pitch().diatonic();
    const int up = Pitch::stepOf(*step - top);
    const int position = top + (up == 0 ? 7 : up);
    const Moment at = e.currentMoment();
    const int alter = e.inputAccidental.value_or(alterInForce(e.score(), e.doc.staff, at, position));
    const Pitch pitch = Pitch::fromDiatonic(position, alter);
    if (!playable(pitch))
        return Result::fail(outOfReach);
    e.inputAccidental.reset();
    e.doc.score = addToChord(e.score(), e.doc.staff, e.doc.voice, at, pitch);
    return {};
}

// Rewrites the current note or rest with another length.
Result changeLength(Editor& e, Duration duration)
{
    const Event* event = e.currentEvent();
    const Moment at = e.currentMoment();
    std::vector<NewNote> notes;
    if (event) {
        for (const Note& note : event->notes)
            notes.push_back({note.pitch(), false});
    }
    e.doc.score = writeEvent(e.score(), e.doc.staff, e.doc.voice, at, duration.length(), notes);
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
    // Pressing the same key again makes it double.
    if (std::ranges::all_of(e.currentEvent()->notes, [&](const Note& n) { return n.pitch().alter == alter; }))
        alter *= 2;
    const auto& notes = e.currentEvent()->notes;
    if (!std::ranges::all_of(notes, [&](const Note& n) { return playable({n.pitch().step, alter, n.pitch().octave}); }))
        return Result::fail(outOfReach);
    e.doc.score = mapTiedEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(),
                               [&](const Pitch& p, const BarInfo&) { return Pitch{p.step, alter, p.octave}; });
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
                                    : mapTiedEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(), change);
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
    const Duration duration = e.currentEvent()->duration;
    e.doc.score = writeEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(), duration.length(), {});
    return {};
}

Result repeatMusic(Editor& e, const Args& args)
{
    const auto [range, error] = resolveRange(e, args);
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
    const auto [range, error] = resolveRange(e, args);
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
        const Range copy{staff, range->start, range->end};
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
    e.doc.selection = Range{to, range->start, range->end, staves - 1};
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
    if (!interval || std::abs(*interval) < 2 || std::abs(*interval) > 50)
        return Result::fail("Type an interval such as 3, or -8 for an octave down.");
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
    Fraction start;
    eventAt(e.score(), staff, e.doc.voice, at, &start);
    moveOrExtend(e, args, staff, {at.bar, start}, e.anchor && e.anchor->wholeBars);
    return {};
}

// A place in the score, as `staff`, `bar` (from 0) and `offset` in whole notes ("3/8").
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
    if (!num || !den || *num < 0 || *den < 1 || !Fraction(*num, *den).isMultipleOf({1, 64})
        || Fraction(*num, *den) >= e.score().barInfo[bar].length())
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
    eventAt(e.score(), staff, e.doc.voice, *at, &start);
    if (!args.has("extend"))
        e.anchor.reset();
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
    const int position = e.score().staves[staff]->instrument.soundingPosition(*written);
    const Pitch pitch = Pitch::fromDiatonic(position, e.inputAccidental.value_or(
        alterInForce(e.score(), staff, *at, position)));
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
        e.doc.cursor = advance(e.score(), *at, event->duration.length());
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

std::string describeBars(int first, int end)
{
    return end - first == 1 ? "bar " + std::to_string(first + 1)
                            : "bars " + std::to_string(first + 1) + " to " + std::to_string(end);
}

Result setKey(Editor& e, const Args& args)
{
    const auto fifths = keyFromText(args.text("key"));
    if (!fifths)
        return Result::fail("Type a key such as D, Bb or F#m.");
    const auto [first, end] = barsFor(e, [](const BarInfo& a, const BarInfo& b) { return a.fifths == b.fifths; });
    e.doc.score = withKey(e.score(), first, end, *fifths);
    return {true, "Changed the key of " + describeBars(first, end) + "."};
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
    return {true, "Changed the time signature of " + describeBars(first, end + e.score().barCount() - before) + "."};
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
    const auto [range, error] = resolveRange(e, args);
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
    const Result copied = copyMusic(e, args);
    return copied.ok ? deleteMusic(e, args) : copied;
}

Result pasteMusic(Editor& e, const Args&)
{
    if (!e.clipboard)
        return Result::fail("Nothing has been copied yet.");
    const Clipping& clip = *e.clipboard;
    const Moment to = e.doc.selection ? e.doc.selection->start
        : e.mode == Mode::Write       ? e.doc.cursor
                                      : e.currentMoment();
    const int staff = e.doc.selection ? e.doc.selection->staff : e.doc.staff;
    const Fraction length = distance(clip.score, clip.range.start, clip.range.end);
    e.doc.score = pasteRange(e.score(), clip.score, clip.range, staff, to);
    const int staves = std::min(clip.range.moreStaves + 1, e.score().staffCount() - staff);
    const Range pasted{staff, to, advance(e.score(), to, length), staves - 1};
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
    const Moment at = e.doc.selection ? e.doc.selection->start : e.currentMoment();
    const Range one{e.doc.staff, {at.bar, 0}, {at.bar + 1, 0}};
    const Range& like = e.doc.selection ? *e.doc.selection : one;
    const int count = args.number("count").value_or(
        like.end.bar + (like.end.offset > Fraction(0) ? 1 : 0) - like.start.bar);
    if (count < 1 || count > 1000)
        return Result::fail("Type a number of bars from 1 to 1000.");
    e.doc.score = insertBars(e.score(), at.bar, count);
    moveCursor(e, {at.bar, 0});
    return {true, "Inserted " + plural(count, "bar") + " at bar " + std::to_string(at.bar + 1) + "."};
}

Result appendBar(Editor& e, const Args&)
{
    e.doc.score = insertBars(e.score(), e.score().barCount(), 1);
    return {true, "Added bar " + std::to_string(e.score().barCount()) + "."};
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

Result goTo(Editor& e, const Args& args)
{
    const auto bar = args.number("bar");
    if (!bar || *bar < 1 || *bar > e.score().barCount())
        return Result::fail("Type a bar number from 1 to " + std::to_string(e.score().barCount()) + ".");
    moveCursor(e, {*bar - 1, 0});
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
        const Moment at = e.currentMoment();
        moveCursor(e, at.bar > last ? Moment{last, 0} : at);
        e.mode = Mode::Edit;
        e.inputAccidental.reset();
    } else {
        e.doc.selection.reset();
        e.anchor.reset();
    }
    return {};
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
        {"cursor.goto", "Go to bar", K::Navigate, goTo, false, P::GoTo, "bar"},

        {"input.duration", "Set the length of the next notes", K::Navigate, setInputDuration},
        {"input.dot", "Dot the next notes", K::Navigate, toggleInputDot},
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
        {"app.palette", "Search all commands", K::App, windowCommand(&WindowActions::showPalette)},
        {"app.keys", "Change keys", K::App, windowCommand(&WindowActions::showKeys)},
        {"app.cheatSheet", "Cheat sheet", K::App, windowCommand(&WindowActions::showCheatSheet)},
        {"app.keypad", "Show or hide the Keypad", K::App, windowCommand(&WindowActions::toggleKeypad)},
        {"app.keypadPage", "Turn the Keypad page", K::App, windowCommand(&WindowActions::turnKeypad)},
        {"view.zoom", "Zoom", K::App, windowCommand(&WindowActions::zoom)},
        {"view.size", "Size of the interface", K::App, windowCommand(&WindowActions::resizeInterface)},
        {"view.contrast", "High contrast", K::App, windowCommand(&WindowActions::toggleContrast)},
        {"play.toggle", "Play or stop", K::App, togglePlayback},
    };
}

const Command* CommandRegistry::find(std::string_view id) const
{
    const auto it = std::ranges::find(m_commands, id, &Command::id);
    return it == m_commands.end() ? nullptr : &*it;
}

Result CommandRegistry::execute(Editor& editor, std::string_view id, const Args& args) const
{
    const Command* command = find(id);
    if (!command)
        return Result::fail("Unknown command: " + std::string(id));
    if (command->unavailable) {
        if (std::string reason = command->unavailable(editor); !reason.empty())
            return Result::fail(std::move(reason));
    }
    if (command->kind != CommandKind::Edit)
        return command->run(editor, args);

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
    if (edit)
        editor.lastEdit = std::move(edit);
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

std::vector<int> sendTargets(const Editor& editor, const std::string& filter)
{
    const int source = editor.doc.selection ? editor.doc.selection->staff : editor.doc.staff;
    const std::string wanted = lower(filter);
    std::vector<int> startsWith;
    std::vector<int> contains;
    for (int i = 0; i < editor.score().staffCount(); ++i) {
        const size_t at = lower(editor.score().staffName(i)).find(wanted);
        if (i == source || at == std::string::npos)
            continue;
        (at == 0 ? startsWith : contains).push_back(i);
    }
    startsWith.insert(startsWith.end(), contains.begin(), contains.end());
    return startsWith;
}

} // namespace toccata
