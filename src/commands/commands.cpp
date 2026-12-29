#include "commands/commands.h"

#include "model/edit.h"

#include <algorithm>
#include <charconv>
#include <cstdlib>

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

std::string plural(int n, const std::string& word)
{
    return std::to_string(n) + " " + word + (n == 1 ? "" : "s");
}

std::string noNote(const Editor& e)
{
    const Event* event = e.currentEvent();
    return event && !event->isRest() ? "" : "There is no note here.";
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
    if (!args.has("target")) {
        if (e.doc.selection)
            return {e.doc.selection, ""};
        return {std::nullopt, "Nothing is selected."};
    }
    const Score& score = e.score();
    const std::string target = args.text("target");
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
    return middleLine(score.staves[staff]->instrument.clef);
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
    e.inputAccidental.reset();
    return writeAtCursor(e, {{Pitch::fromDiatonic(position, alter), false}});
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
    e.inputAccidental.reset();
    e.doc.score = addToChord(e.score(), e.doc.staff, e.doc.voice, at, Pitch::fromDiatonic(position, alter));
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

Result toggleNoteDot(Editor& e, const Args&)
{
    Duration duration = e.currentEvent()->duration;
    duration.dots = duration.dots ? 0 : 1;
    return changeLength(e, duration);
}

Result setNoteAccidental(Editor& e, const Args& args)
{
    const int alter = args.number("alter").value_or(0);
    e.doc.score = mapTiedEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(),
                               [&](const Pitch& p, const BarInfo&) { return Pitch{p.step, alter, p.octave}; });
    return {};
}

bool playable(const Pitch& p)
{
    return p.midi() >= 0 && p.midi() <= 127;
}

Result moveNote(Editor& e, const Args& args)
{
    const int steps = args.number("steps").value_or(1);
    bool ok = true;
    Score changed = mapTiedEvent(e.score(), e.doc.staff, e.doc.voice, e.currentMoment(),
                                 [&](const Pitch& p, const BarInfo& bar) {
                                     const Pitch moved = transposeDiatonic(p, steps, bar.fifths);
                                     ok = ok && playable(moved);
                                     return moved;
                                 });
    if (!ok)
        return Result::fail("The note cannot go any further.");
    e.doc.score = std::move(changed);
    return {};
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
    const Instrument& instrument = e.score().staves[to]->instrument;

    Score changed = copyRange(e.score(), *range, to, range->start);
    const Range copy{to, range->start, range->end};
    const int octaves = octavesToFit(changed, copy, instrument);
    if (octaves != 0) {
        changed = mapPitches(changed, copy, [&](const Pitch& p, const BarInfo& bar) {
            return transposeDiatonic(p, 7 * octaves, bar.fifths);
        });
    }
    e.doc.score = std::move(changed);
    e.doc.staff = to;
    e.doc.cursor = copy.start;
    e.doc.lastEntered.reset();
    e.doc.selection = copy;
    std::string message = "Sent " + describeLength(e.score(), copy) + " to " + instrument.name;
    if (octaves != 0)
        message += ", " + plural(std::abs(octaves), "octave") + (octaves > 0 ? " up" : " down") + " to fit its range";
    return {true, message + "."};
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
    if (!to && forward && e.mode == Mode::Write)
        to = Moment{e.score().barCount(), 0};
    moveCursor(e, to.value_or(from));
    return {};
}

Result moveByBar(Editor& e, const Args& args)
{
    const int last = e.score().barCount() - 1;
    int bar = e.doc.cursor.bar + args.number("by").value_or(1);
    moveCursor(e, {std::clamp(bar, 0, last), 0});
    return {};
}

Result moveByStaff(Editor& e, const Args& args)
{
    const int staff = e.doc.staff + args.number("by").value_or(1);
    if (staff < 0 || staff >= e.score().staffCount())
        return Result::fail("There are no more staves in that direction.");
    e.doc.staff = staff;
    Moment at = e.doc.cursor;
    Fraction start;
    eventAt(e.score(), staff, e.doc.voice, at, &start);
    moveCursor(e, {at.bar, start});
    return {};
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
    moveCursor(e, e.doc.cursor);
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
    e.inputDuration.dots = e.inputDuration.dots ? 0 : 1;
    return {};
}

Result setInputAccidental(Editor& e, const Args& args)
{
    const int alter = args.number("alter").value_or(0);
    if (e.inputAccidental == alter)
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

std::string notWriteMode(const Editor& e)
{
    return e.mode == Mode::Write ? "" : "Press I to write notes.";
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
        {"cursor.goto", "Go to bar", K::Navigate, goTo, false, P::GoTo, "bar"},

        {"input.duration", "Set the length of the next notes", K::Navigate, setInputDuration},
        {"input.dot", "Dot the next notes", K::Navigate, toggleInputDot},
        {"input.accidental", "Accidental for the next note", K::Navigate, setInputAccidental},

        {"note.enter", "Enter note", K::Edit, enterNote, false, P::None, "", notWriteMode},
        {"note.rest", "Enter rest", K::Edit, [](Editor& e, const Args&) { return writeAtCursor(e, {}); },
         false, P::None, "", notWriteMode},
        {"note.chord", "Add note to chord", K::Edit, addNoteToChord, false, P::None, "", noNote},
        {"note.move", "Move note up or down", K::Edit, moveNote, false, P::None, "", noNote},
        {"note.duration", "Change note length", K::Edit, setNoteDuration, false, P::None, "", noEvent},
        {"note.dot", "Add or remove dot", K::Edit, toggleNoteDot, false, P::None, "", noEvent},
        {"note.accidental", "Change accidental", K::Edit, setNoteAccidental, false, P::None, "", noNote},
        {"note.makeRest", "Turn note into rest", K::Edit, makeRest, false, P::None, "", noNote},

        {"music.repeat", "Repeat music", K::Edit, repeatMusic, true},
        {"music.send", "Send to instrument", K::Edit, sendMusic, true, P::SendTo, "to",
         [](const Editor& e) { return std::string(e.score().staffCount() > 1 ? "" : "There is no other instrument."); }},
        {"music.transpose", "Transpose", K::Edit, transposeMusic, true, P::Transpose, "interval"},

        {"edit.undo", "Undo", K::App, [](Editor& e, const Args&) { return restore(e, e.undo()); },
         false, P::None, "", noUndo},
        {"edit.redo", "Redo", K::App, [](Editor& e, const Args&) { return restore(e, e.redo()); },
         false, P::None, "", noRedo},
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
    Result result = command->run(editor, args);
    if (result.ok)
        editor.pushUndo(std::move(before));
    else
        editor.doc = std::move(before);
    return result;
}

std::vector<int> sendTargets(const Editor& editor, const std::string& filter)
{
    const int source = editor.doc.selection ? editor.doc.selection->staff : editor.doc.staff;
    const std::string wanted = lower(filter);
    std::vector<int> startsWith;
    std::vector<int> contains;
    for (int i = 0; i < editor.score().staffCount(); ++i) {
        const size_t at = lower(editor.score().staves[i]->instrument.name).find(wanted);
        if (i == source || at == std::string::npos)
            continue;
        (at == 0 ? startsWith : contains).push_back(i);
    }
    startsWith.insert(startsWith.end(), contains.begin(), contains.end());
    return startsWith;
}

} // namespace toccata
