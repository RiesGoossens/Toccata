#include "model/edit.h"

#include <algorithm>

namespace toccata {
namespace {

// A piece of a voice before it is turned back into note values.
struct Piece {
    Fraction start;
    Fraction length;
    std::vector<Note> notes;
    Id id = 0;                        // 0 = needs a new one
    std::optional<Duration> duration; // set when the piece is an untouched event

    Fraction end() const { return start + length; }
};

// Splits a length into note values that line up with the beat.
std::vector<Duration> splitOnBeat(Fraction start, Fraction length)
{
    std::vector<Duration> out;
    while (length > Fraction(0)) {
        Duration best{NoteValue::SixtyFourth, 0};
        for (int v = 0; v <= int(NoteValue::SixtyFourth); ++v) {
            const Duration d{NoteValue(v), 0};
            if (d.length() <= length && start.isMultipleOf(d.length())) {
                best = d;
                break;
            }
        }
        out.push_back(best);
        start += best.length();
        length -= best.length();
    }
    return out;
}

std::vector<Piece> piecesOf(const Voice& voice, Fraction barLength)
{
    if (voice.events.empty())
        return {Piece{0, barLength, {}, 0, {}}};
    std::vector<Piece> out;
    Fraction t;
    for (const Event& event : voice.events) {
        out.push_back({t, event.duration.length(), event.notes, event.id, event.duration});
        t += event.duration.length();
    }
    return out;
}

Voice voiceFrom(const std::vector<Piece>& pieces, Fraction barLength, Id& nextId)
{
    Voice voice;
    if (pieces.size() == 1 && pieces[0].notes.empty() && pieces[0].length == barLength)
        return voice;
    for (const Piece& piece : pieces) {
        std::vector<Duration> parts;
        const auto single = piece.duration ? piece.duration : Duration::fromLength(piece.length);
        if (single && (piece.duration || !piece.notes.empty()))
            parts = {*single};
        else
            parts = splitOnBeat(piece.start, piece.length);
        for (size_t i = 0; i < parts.size(); ++i) {
            Event event{i == 0 && piece.id ? piece.id : nextId++, parts[i], piece.notes};
            for (Note& note : event.notes) {
                if (i > 0 || note.id == 0)
                    note.id = nextId++;
                if (i + 1 < parts.size())
                    note.tiedToNext = true;
            }
            voice.events.push_back(std::move(event));
        }
    }
    return voice;
}

void setBar(Score& score, int staff, int bar, Bar value)
{
    auto copy = std::make_shared<Staff>(*score.staves[staff]);
    copy->bars[bar] = std::make_shared<const Bar>(std::move(value));
    score.staves[staff] = std::move(copy);
}

Bar editableBar(const Score& score, int staff, int bar, int voice)
{
    Bar copy = score.bar(staff, bar);
    if (int(copy.voices.size()) <= voice)
        copy.voices.resize(voice + 1);
    return copy;
}

// Replaces part of one bar. The piece must fit inside the bar.
void writeInBar(Score& score, int staff, int voice, int bar, Piece piece)
{
    const Fraction barLength = score.barInfo[bar].length();
    Bar copy = editableBar(score, staff, bar, voice);
    std::vector<Piece> result;
    bool placed = false;
    const auto place = [&] {
        if (!placed)
            result.push_back(piece);
        placed = true;
    };
    for (Piece& old : piecesOf(copy.voices[voice], barLength)) {
        if (old.end() <= piece.start) {
            result.push_back(std::move(old));
            continue;
        }
        if (old.start >= piece.end()) {
            place();
            result.push_back(std::move(old));
            continue;
        }
        if (old.start < piece.start) {
            Piece before{old.start, piece.start - old.start, old.notes, old.id, {}};
            for (Note& note : before.notes)
                note.tiedToNext = false;
            result.push_back(std::move(before));
        }
        place();
        if (old.end() > piece.end())
            result.push_back({piece.end(), old.end() - piece.end(), {}, 0, {}});
    }
    copy.voices[voice] = voiceFrom(result, barLength, score.nextId);
    setBar(score, staff, bar, std::move(copy));
}

// Removes ties that no longer lead to the same pitch.
void dropDanglingTies(Score& score, int staff, int voice, int firstBar, int lastBar)
{
    for (int bar = std::max(0, firstBar); bar <= std::min(lastBar, score.barCount() - 1); ++bar) {
        if (voice >= int(score.bar(staff, bar).voices.size()))
            continue;
        Bar copy = score.bar(staff, bar);
        bool changed = false;
        Fraction t;
        for (Event& event : copy.voices[voice].events) {
            const Moment next = advance(score, {bar, t}, event.duration.length());
            t += event.duration.length();
            const Event* after = eventAt(score, staff, voice, next);
            for (Note& note : event.notes) {
                if (!note.tiedToNext)
                    continue;
                const bool leads = after && std::ranges::any_of(after->notes, [&](const Note& n) {
                    return n.content == note.content;
                });
                if (!leads) {
                    note.tiedToNext = false;
                    changed = true;
                }
            }
        }
        if (changed)
            setBar(score, staff, bar, std::move(copy));
    }
}

void write(Score& score, int staff, int voice, Moment at, Fraction length, const std::vector<Note>& notes)
{
    while (length > Fraction(0)) {
        if (at.bar >= score.barCount())
            score = withBarCount(score, at.bar + 1);
        const Fraction part = std::min(length, score.barInfo[at.bar].length() - at.offset);
        Piece piece{at.offset, part, notes, 0, {}};
        for (Note& note : piece.notes) {
            note.id = 0;
            note.tiedToNext = note.tiedToNext || part < length;
        }
        writeInBar(score, staff, voice, at.bar, std::move(piece));
        at = {at.bar + 1, 0};
        length -= part;
    }
}

void sortNotes(Event& event)
{
    std::ranges::sort(event.notes, {}, [](const Note& n) {
        return std::pair(n.pitch().diatonic(), n.pitch().alter);
    });
}

// Applies `change` to the event at a moment.
void changeEvent(Score& score, int staff, int voice, Moment at, const std::function<void(Event&)>& change)
{
    Bar copy = score.bar(staff, at.bar);
    Fraction t;
    for (Event& event : copy.voices[voice].events) {
        if (t == at.offset) {
            change(event);
            sortNotes(event);
        }
        t += event.duration.length();
    }
    setBar(score, staff, at.bar, std::move(copy));
}

bool isTiedOnward(const Event* event)
{
    return event && std::ranges::any_of(event->notes, &Note::tiedToNext);
}

// Start of every event in the tied chain that contains `at`.
std::vector<Moment> tiedChain(const Score& score, int staff, int voice, Moment at)
{
    Fraction start;
    const Event* event = eventAt(score, staff, voice, at, &start);
    if (!event)
        return {};
    std::vector<Moment> chain{{at.bar, start}};
    while (const auto previous = previousMoment(score, staff, voice, chain.front())) {
        if (!isTiedOnward(eventAt(score, staff, voice, *previous)))
            break;
        chain.insert(chain.begin(), *previous);
    }
    while (isTiedOnward(eventAt(score, staff, voice, chain.back()))) {
        const auto next = nextMoment(score, staff, voice, chain.back());
        if (!next)
            break;
        chain.push_back(*next);
    }
    return chain;
}

} // namespace

Score withBarCount(const Score& score, int count)
{
    if (count <= score.barCount())
        return score;
    Score out = score;
    out.barInfo.resize(count, score.barInfo.empty() ? BarInfo{} : score.barInfo.back());
    const auto emptyBar = std::make_shared<const Bar>();
    for (StaffPtr& staff : out.staves) {
        auto copy = std::make_shared<Staff>(*staff);
        copy->bars.resize(count, emptyBar);
        staff = std::move(copy);
    }
    return out;
}

Score writeEvent(const Score& score, int staff, int voice, Moment at, Fraction length,
                 const std::vector<NewNote>& notes)
{
    Score out = score;
    Event event;
    for (const NewNote& note : notes)
        event.notes.push_back({0, note.pitch, note.tiedToNext});
    sortNotes(event);
    write(out, staff, voice, at, length, event.notes);
    dropDanglingTies(out, staff, voice, at.bar - 1, advance(out, at, length).bar);
    return out;
}

Score copyRange(const Score& score, const Range& source, int toStaff, Moment to)
{
    Score out = score;
    const Moment sourceEnd = std::min(source.end, Moment{score.barCount(), 0});
    if (source.start >= sourceEnd)
        return out;
    const Fraction total = distance(score, source.start, sourceEnd);
    int voices = 1;
    for (int bar = source.start.bar; bar < score.barCount() && bar <= sourceEnd.bar; ++bar)
        voices = std::max(voices, int(score.bar(source.staff, bar).voices.size()));

    for (int voice = 0; voice < voices; ++voice) {
        Moment from = source.start;
        Moment at = to;
        Fraction left = total;
        while (left > Fraction(0)) {
            Fraction start;
            const Event* event = eventAt(score, source.staff, voice, from, &start);
            Fraction length = event ? start + event->duration.length() - from.offset
                                    : score.barInfo[from.bar].length() - from.offset;
            length = std::min(length, left);
            write(out, toStaff, voice, at, length, event ? event->notes : std::vector<Note>{});
            from = advance(score, from, length);
            at = advance(out, at, length);
            left -= length;
        }
        dropDanglingTies(out, toStaff, voice, to.bar - 1, at.bar);
    }
    return out;
}

Score mapPitches(const Score& score, const Range& range,
                 const std::function<Pitch(const Pitch&, const BarInfo&)>& change)
{
    Score out = score;
    int voices = 0;
    const int lastBar = std::min(range.end.bar, score.barCount() - 1);
    for (int bar = range.start.bar; bar <= lastBar; ++bar) {
        Bar copy = score.bar(range.staff, bar);
        voices = std::max(voices, int(copy.voices.size()));
        for (Voice& voice : copy.voices) {
            Fraction t;
            for (Event& event : voice.events) {
                const Moment at{bar, t};
                t += event.duration.length();
                if (at < range.start || at >= range.end)
                    continue;
                for (Note& note : event.notes)
                    note.content = change(note.pitch(), score.barInfo[bar]);
                sortNotes(event);
            }
        }
        setBar(out, range.staff, bar, std::move(copy));
    }
    for (int voice = 0; voice < voices; ++voice)
        dropDanglingTies(out, range.staff, voice, range.start.bar - 1, lastBar);
    return out;
}

Score mapTiedEvent(const Score& score, int staff, int voice, Moment at,
                   const std::function<Pitch(const Pitch&, const BarInfo&)>& change)
{
    Score out = score;
    for (const Moment& m : tiedChain(score, staff, voice, at)) {
        changeEvent(out, staff, voice, m, [&](Event& event) {
            for (Note& note : event.notes)
                note.content = change(note.pitch(), score.barInfo[m.bar]);
        });
    }
    return out;
}

Score addToChord(const Score& score, int staff, int voice, Moment at, const Pitch& pitch)
{
    Score out = score;
    const std::vector<Moment> chain = tiedChain(score, staff, voice, at);
    for (size_t i = 0; i < chain.size(); ++i) {
        changeEvent(out, staff, voice, chain[i], [&](Event& event) {
            const bool present = std::ranges::any_of(
                event.notes, [&](const Note& n) { return n.pitch() == pitch; });
            if (!event.isRest() && !present)
                event.notes.push_back({out.nextId++, pitch, i + 1 < chain.size()});
        });
    }
    return out;
}

int alterInForce(const Score& score, int staff, Moment at, int diatonic)
{
    int alter = 0;
    if (score.barCount() > 0)
        alter = keyAlter(score.barInfo[std::min(at.bar, score.barCount() - 1)].fifths, Pitch::stepOf(diatonic));
    if (at.bar >= score.barCount())
        return alter;
    Fraction latest(-1);
    for (const Voice& voice : score.bar(staff, at.bar).voices) {
        Fraction t;
        for (const Event& event : voice.events) {
            if (t >= at.offset)
                break;
            for (const Note& note : event.notes) {
                if (note.pitch().diatonic() == diatonic && t >= latest) {
                    alter = note.pitch().alter;
                    latest = t;
                }
            }
            t += event.duration.length();
        }
    }
    return alter;
}

} // namespace toccata
