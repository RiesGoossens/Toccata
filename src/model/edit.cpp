#include "model/edit.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace toccata {
namespace {

// A piece of a voice before it is turned back into note values: a note, a rest or a triplet.
struct Piece {
    Fraction start;
    Fraction length;
    Event event = {};                 // ID 0 = needs a new one; a triplet has only its ID here
    std::optional<Duration> duration = {}; // set when the piece is an untouched event
    // The notes of a triplet, measured as they are written, from 0. ratio() of that is the real time.
    std::vector<Piece> inner = {};

    Fraction end() const { return start + length; }
    Fraction ratio() const { return {normalCount(event.tupletNotes), event.tupletNotes}; }
};

// The place of a group of notes, which has only an ID and the number of its notes.
Event groupEvent(int notes, Id id = 0)
{
    Event event;
    event.id = id;
    event.tupletNotes = notes;
    return event;
}

const Fraction finest(1, 64);

Fraction roundedDown(Fraction t)
{
    const Fraction n = t / finest;
    return finest * Fraction(n.num() / n.den());
}

Fraction roundedUp(Fraction t)
{
    const Fraction down = roundedDown(t);
    return down == t ? t : down + finest;
}

// A length that can be written: a dotted 64th, for example, cannot.
Fraction writable(Fraction length)
{
    return std::max(finest, roundedDown(length));
}

void sortNotes(Event& event)
{
    const auto sort = [](std::vector<Note>& notes) {
        std::ranges::sort(notes, {}, [](const Note& n) { return std::pair(n.pitch().diatonic(), n.pitch().alter); });
    };
    sort(event.notes);
    for (Grace& grace : event.graces)
        sort(grace.notes);
}

// The signs that belong to the end of a note.
constexpr unsigned atTheEnd = breaths | Glissando;

// Splits a length into note values that line up with the beat.
std::vector<Duration> splitOnBeat(Fraction start, Fraction length, const BarInfo& info)
{
    std::vector<Duration> out;
    if (info.pickup)
        start += info.fullLength() - info.length();
    if (info.beatUnit == 8 && info.beats % 3 == 0) {
        // In 6/8 and the like, each dotted quarter is handled by itself.
        const Fraction beat(3, 8);
        while (length > Fraction(0)) {
            const Fraction into = start - beat * Fraction((start / beat).num() / (start / beat).den());
            const Fraction part = std::min(length, beat - into);
            if (part == beat)
                out.push_back({NoteValue::Quarter, 1});
            else
                std::ranges::copy(splitOnBeat(into, part, BarInfo{}), std::back_inserter(out));
            start += part;
            length -= part;
        }
        return out;
    }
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
        return {Piece{0, barLength}};
    std::vector<Piece> out;
    Fraction t;
    for (const Event& event : voice.events) {
        if (event.triplet) {
            if (out.empty() || out.back().inner.empty() || out.back().event.id != event.triplet) {
                out.push_back({t, 0, groupEvent(event.tupletNotes, event.triplet)});
            }
            Piece& triplet = out.back();
            const Fraction at = triplet.inner.empty() ? Fraction(0) : triplet.inner.back().end();
            triplet.inner.push_back({at, event.duration.length(), event, event.duration});
            triplet.length += event.length();
        } else {
            out.push_back({t, event.length(), event, event.duration});
        }
        t += event.length();
    }
    return out;
}

// Turns a note or rest into events.
void render(std::vector<Event>& out, const Piece& piece, const BarInfo& info, Id triplet, int tupletNotes, Id& nextId)
{
    std::vector<Duration> parts;
    const auto single = piece.duration ? piece.duration : Duration::fromLength(piece.length);
    if (single && (piece.duration || !piece.event.isRest()))
        parts = {*single};
    else
        parts = splitOnBeat(piece.start, piece.length, info);
    for (size_t i = 0; i < parts.size(); ++i) {
        Event event = i == 0 ? piece.event : continuation(piece.event);
        if (i + 1 < parts.size())
            event = beginning(std::move(event));
        if (event.isRest())
            event = Event{event.id, {}, {}};
        event.duration = parts[i];
        event.triplet = triplet;
        event.tupletNotes = tupletNotes;
        if (event.id == 0)
            event.id = nextId++;
        for (Note& note : event.notes) {
            if (note.id == 0)
                note.id = nextId++;
        }
        for (Grace& grace : event.graces) {
            for (Note& note : grace.notes) {
                if (note.id == 0)
                    note.id = nextId++;
            }
        }
        out.push_back(std::move(event));
    }
}

Voice voiceFrom(const std::vector<Piece>& pieces, const BarInfo& info, Id& nextId)
{
    Voice voice;
    if (pieces.size() == 1 && pieces[0].inner.empty() && pieces[0].event.isRest() && pieces[0].length == info.length())
        return voice;
    for (const Piece& piece : pieces) {
        if (piece.inner.empty()) {
            render(voice.events, piece, info, 0, 3, nextId);
            continue;
        }
        const Id triplet = piece.event.id ? piece.event.id : nextId++;
        for (const Piece& part : piece.inner)
            render(voice.events, part, BarInfo{}, triplet, piece.event.tupletNotes, nextId);
    }
    return voice;
}

// The notes of a triplet as normal ones, moved to the nearest time that can be written.
std::vector<Piece> withoutTriplet(const Piece& triplet)
{
    std::vector<Piece> out;
    for (const Piece& part : triplet.inner) {
        const Fraction start = roundedDown(part.start * triplet.ratio());
        const Fraction end = roundedDown(part.end() * triplet.ratio());
        if (end > start)
            out.push_back({triplet.start + start, end - start, part.event});
    }
    return out;
}

// Cuts a piece in two at a time after its start. A note is tied to its second half.
std::pair<std::vector<Piece>, std::vector<Piece>> split(const Piece& piece, Fraction length)
{
    std::pair<std::vector<Piece>, std::vector<Piece>> out;
    const Fraction rest = piece.length - length;
    if (piece.inner.empty()) {
        out.first = {{piece.start, length, beginning(piece.event)}};
        out.second = {{piece.start + length, rest, continuation(piece.event)}};
        return out;
    }
    const auto cut = [](const std::vector<Piece>& pieces, Fraction at) {
        std::pair<std::vector<Piece>, std::vector<Piece>> halves;
        for (const Piece& p : pieces) {
            if (p.end() <= at) {
                halves.first.push_back(p);
            } else if (p.start >= at) {
                halves.second.push_back(p);
            } else {
                auto [before, after] = split(p, at - p.start);
                halves.first.insert(halves.first.end(), before.begin(), before.end());
                halves.second.insert(halves.second.end(), after.begin(), after.end());
            }
        }
        return halves;
    };
    const Fraction written = length / piece.ratio();
    if (!written.isMultipleOf(finest))
        return cut(withoutTriplet(piece), piece.start + length);
    auto [before, after] = cut(piece.inner, written);
    for (Piece& p : after)
        p.start -= written;
    Event second = piece.event;
    second.id = 0;
    out.first = {{piece.start, length, piece.event, {}, std::move(before)}};
    out.second = {{piece.start + length, rest, second, {}, std::move(after)}};
    return out;
}

// Puts a piece over others. What it cuts short ends there, and is followed by a rest.
std::vector<Piece> overlay(std::vector<Piece> pieces, const Piece& piece)
{
    std::vector<Piece> result;
    bool placed = false;
    const auto place = [&] {
        if (!placed)
            result.push_back(piece);
        placed = true;
    };
    for (Piece& old : pieces) {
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
            for (Piece& before : split(old, piece.start - old.start).first)
                result.push_back(std::move(before));
            Piece& last = result.back().inner.empty() ? result.back() : result.back().inner.back();
            for (Note& note : last.event.notes)
                note.tiedToNext = false;
        }
        place();
        if (old.end() > piece.end())
            result.push_back({piece.end(), old.end() - piece.end()});
    }
    return result;
}

void setBar(Score& score, int staff, int bar, Bar value)
{
    // A second voice exists only while it has something in it.
    while (value.voices.size() > 1 && value.voices.back().events.empty())
        value.voices.pop_back();
    auto copy = std::make_shared<Staff>(*score.staves[staff]);
    copy->bars[bar] = std::make_shared<const Bar>(std::move(value));
    score.staves[staff] = std::move(copy);
}

void setVoice(Score& score, int staff, int voice, int bar, const std::vector<Piece>& pieces)
{
    Bar copy = score.bar(staff, bar);
    if (int(copy.voices.size()) <= voice)
        copy.voices.resize(size_t(voice) + 1);
    Voice& target = copy.voices[size_t(voice)];
    target = voiceFrom(pieces, score.barInfo[bar], score.nextId);
    if (voice > 0 && std::ranges::all_of(target.events, [](const Event& e) { return e.isRest() && !e.triplet; }))
        target.events.clear();
    setBar(score, staff, bar, std::move(copy));
}

std::vector<Piece> piecesAt(const Score& score, int staff, int voice, int bar)
{
    const Bar& b = score.bar(staff, bar);
    return piecesOf(voice < int(b.voices.size()) ? b.voices[size_t(voice)] : Voice{}, score.barInfo[bar].length());
}

int voiceCount(const Score& score, int staff, int firstBar, int lastBar)
{
    int voices = 1;
    for (int bar = std::max(0, firstBar); bar < score.barCount() && bar <= lastBar; ++bar)
        voices = std::max(voices, int(score.bar(staff, bar).voices.size()));
    return voices;
}

// Removes ties that no longer lead to the same pitch.
void dropDanglingTies(Score& score, int staff, int voice, int firstBar, int lastBar)
{
    for (int bar = std::max(0, firstBar); bar <= std::min(lastBar, score.barCount() - 1); ++bar) {
        if (voice >= int(score.bar(staff, bar).voices.size()))
            continue;
        std::optional<Bar> copy;
        Fraction t;
        const std::vector<Event>& events = score.bar(staff, bar).voices[size_t(voice)].events;
        for (size_t i = 0; i < events.size(); ++i) {
            const Event& event = events[i];
            t += event.length();
            if (std::ranges::none_of(event.notes, &Note::tiedToNext))
                continue;
            const Event* after = i + 1 < events.size() ? &events[i + 1] : eventAt(score, staff, voice, {bar + 1, 0});
            for (size_t n = 0; n < event.notes.size(); ++n) {
                const Note& note = event.notes[n];
                const bool leads = after && std::ranges::any_of(after->notes, [&](const Note& other) {
                    return other.content == note.content;
                });
                if (note.tiedToNext && !leads) {
                    if (!copy)
                        copy = score.bar(staff, bar);
                    copy->voices[size_t(voice)].events[i].notes[n].tiedToNext = false;
                }
            }
        }
        if (copy)
            setBar(score, staff, bar, std::move(*copy));
    }
}

// Keeps only slurs that start and end, one at a time.
void dropBrokenSlurs(Score& score, int staff, int voice)
{
    struct Place {
        int bar;
        size_t event;
    };
    std::vector<Place> badStarts;
    std::vector<Place> badEnds;
    std::optional<Place> open;
    for (int bar = 0; bar < score.barCount(); ++bar) {
        const Bar& b = score.bar(staff, bar);
        if (voice >= int(b.voices.size()))
            continue;
        const std::vector<Event>& events = b.voices[size_t(voice)].events;
        for (size_t i = 0; i < events.size(); ++i) {
            if (events[i].slurEnd) {
                if (!open)
                    badEnds.push_back({bar, i});
                open.reset();
            }
            if (events[i].slurStart) {
                if (open)
                    badStarts.push_back(*open);
                open = Place{bar, i};
            }
        }
    }
    if (open)
        badStarts.push_back(*open);
    const auto clear = [&](const std::vector<Place>& places, bool Event::*flag) {
        for (const Place& p : places) {
            Bar copy = score.bar(staff, p.bar);
            copy.voices[size_t(voice)].events[p.event].*flag = false;
            setBar(score, staff, p.bar, std::move(copy));
        }
    };
    clear(badStarts, &Event::slurStart);
    clear(badEnds, &Event::slurEnd);
}

void repair(Score& score, int staff, int voice, int firstBar, int lastBar)
{
    dropDanglingTies(score, staff, voice, firstBar, lastBar);
    dropBrokenSlurs(score, staff, voice);
}

// Writes a piece over what is there, across as many bars as it needs.
void write(Score& score, int staff, int voice, Moment at, Piece piece)
{
    at.offset = roundedDown(at.offset);
    if (piece.inner.empty())
        piece.length = writable(piece.length);
    std::vector<Piece> left{std::move(piece)};
    while (!left.empty()) {
        Piece next = std::move(left.front());
        left.erase(left.begin());
        if (at.bar >= score.barCount())
            score = withBarCount(score, at.bar + 1);
        const Fraction room = score.barInfo[at.bar].length() - at.offset;
        if (next.length > room) {
            auto [before, after] = split(next, room);
            left.insert(left.begin(), after.begin(), after.end());
            left.insert(left.begin(), before.begin(), before.end());
            continue;
        }
        next.start = at.offset;
        setVoice(score, staff, voice, at.bar, overlay(piecesAt(score, staff, voice, at.bar), next));
        at = advance(score, at, next.length);
    }
}

// The triplet at a moment, if there is one, and the moment as written time from its start.
struct InTriplet {
    size_t index = 0; // in the bar's pieces
    std::vector<Piece> pieces;
    Fraction at;

    Piece& triplet() { return pieces[index]; }
    Fraction written() const { return pieces[index].length / pieces[index].ratio(); }
};

std::optional<InTriplet> findTriplet(const Score& score, int staff, int voice, Moment at)
{
    const auto place = tripletAt(score, staff, voice, at);
    if (!place)
        return std::nullopt;
    InTriplet out;
    out.pieces = piecesAt(score, staff, voice, at.bar);
    while (out.triplet().start != place->first)
        ++out.index;
    out.at = roundedDown((at.offset - place->first) / out.triplet().ratio());
    return out;
}

// Writes inside a triplet, as far as there is room. The length is as written.
void writeInTriplet(Score& score, int staff, int voice, int bar, InTriplet in, Fraction length, Event event)
{
    Piece piece{in.at, std::min(writable(length), in.written() - in.at), std::move(event)};
    in.triplet().inner = overlay(std::move(in.triplet().inner), piece);
    setVoice(score, staff, voice, bar, in.pieces);
}

Event newEvent(const std::vector<NewNote>& notes)
{
    Event event;
    for (const NewNote& note : notes)
        event.notes.push_back({0, note.pitch, note.tiedToNext});
    sortNotes(event);
    return event;
}

// A piece without IDs, for a copy.
Piece copyOf(Piece piece)
{
    piece.event.id = 0;
    for (Note& note : piece.event.notes)
        note.id = 0;
    for (Grace& grace : piece.event.graces) {
        for (Note& note : grace.notes)
            note.id = 0;
    }
    for (Piece& part : piece.inner)
        part = copyOf(std::move(part));
    return piece;
}

// The music of one voice from `start` to `end`, one piece after the other. With `join`, notes that
// were split because of a barline are whole again.
std::vector<Piece> collect(const Score& from, int staff, int voice, Moment start, Moment end, bool join)
{
    std::vector<Piece> out;
    for (int bar = start.bar; bar < from.barCount() && Moment{bar, 0} < end; ++bar) {
        const Fraction low = bar == start.bar ? start.offset : Fraction(0);
        const Fraction high = bar == end.bar ? end.offset : from.barInfo[bar].length();
        bool first = low == Fraction(0);
        for (Piece& whole : piecesAt(from, staff, voice, bar)) {
            std::vector<Piece> parts{std::move(whole)};
            const auto cut = [&](Fraction at, bool keepBefore) {
                std::vector<Piece> kept;
                for (Piece& p : parts) {
                    if (p.start < at && p.end() > at) {
                        auto [before, after] = split(p, at - p.start);
                        auto& half = keepBefore ? before : after;
                        kept.insert(kept.end(), half.begin(), half.end());
                    } else if ((p.end() <= at) == keepBefore) {
                        kept.push_back(std::move(p));
                    }
                }
                parts = std::move(kept);
            };
            cut(low, false);
            cut(high, true);
            for (Piece& part : parts) {
                Piece piece = copyOf(std::move(part));
                Piece* last = out.empty() ? nullptr : &out.back();
                const bool same = join && first && last && last->inner.empty() && piece.inner.empty()
                    && !piece.event.isRest() && last->event.notes.size() == piece.event.notes.size()
                    && !piece.event.slurStart && piece.event.verseCount() == 0 && piece.event.fingering.empty() && piece.event.graces.empty()
                    && !(piece.event.articulations & ~(tremolos | atTheEnd)) && !(last->event.articulations & atTheEnd)
                    && (piece.event.articulations & tremolos) == (last->event.articulations & tremolos)
                    && std::ranges::equal(last->event.notes, piece.event.notes, [](const Note& a, const Note& b) {
                           return a.tiedToNext && a.content == b.content;
                       });
                first = false;
                if (same) {
                    last->length += piece.length;
                    last->duration.reset();
                    last->event.notes = piece.event.notes;
                    last->event.slurEnd = piece.event.slurEnd;
                    last->event.articulations |= piece.event.articulations;
                    last->event.lifts.merge(piece.event.lifts);
                } else {
                    out.push_back(std::move(piece));
                }
            }
        }
    }
    return out;
}

void writeAll(Score& score, int staff, int voice, Moment to, const std::vector<Piece>& pieces)
{
    for (const Piece& piece : pieces) {
        write(score, staff, voice, to, piece);
        to = advance(score, to, piece.length);
    }
}

// The marks of a stretch of one staff, with their distance from its start.
std::vector<Mark> marksIn(const Score& score, int staff, Moment start, Moment end)
{
    std::vector<Mark> out;
    for (int bar = start.bar; bar < score.barCount() && bar <= end.bar; ++bar) {
        for (Mark mark : score.bar(staff, bar).marks) {
            const Moment at{bar, mark.at};
            if (at < start || at >= end)
                continue;
            mark.at = distance(score, start, at);
            if (mark.hasLength())
                mark.length = std::min(mark.length, distance(score, at, end));
            out.push_back(std::move(mark));
        }
    }
    return out;
}

// Replaces the marks of a stretch.
void setMarks(Score& score, int staff, Moment start, Moment end, const std::vector<Mark>& marks)
{
    const auto sorted = [](Bar& bar) {
        std::ranges::stable_sort(bar.marks, {}, [](const Mark& m) { return std::pair(m.at, int(m.kind)); });
    };
    for (int bar = start.bar; bar < score.barCount() && bar <= end.bar; ++bar) {
        const auto inside = [&](const Mark& m) { return Moment{bar, m.at} >= start && Moment{bar, m.at} < end; };
        if (std::ranges::none_of(score.bar(staff, bar).marks, inside))
            continue;
        Bar copy = score.bar(staff, bar);
        std::erase_if(copy.marks, inside);
        setBar(score, staff, bar, std::move(copy));
    }
    for (Mark mark : marks) {
        const Moment at = advance(score, start, mark.at);
        if (at.bar >= score.barCount())
            continue;
        mark.at = at.offset;
        Bar copy = score.bar(staff, at.bar);
        copy.marks.push_back(std::move(mark));
        sorted(copy);
        setBar(score, staff, at.bar, std::move(copy));
    }
}

// Removes changes to the clef that is there already.
void dropNeedlessClefs(Score& score, int staff)
{
    Clef now = score.staves[staff]->instrument.clef;
    for (int bar = 0; bar < score.barCount(); ++bar) {
        if (score.bar(staff, bar).clefs.empty())
            continue;
        std::vector<ClefChange> kept;
        for (const ClefChange& c : score.bar(staff, bar).clefs) {
            if (c.clef != now)
                kept.push_back(c);
            now = c.clef;
        }
        if (kept == score.bar(staff, bar).clefs)
            continue;
        Bar copy = score.bar(staff, bar);
        copy.clefs = std::move(kept);
        setBar(score, staff, bar, std::move(copy));
    }
}

// Puts a clef at a moment, in place of one that is there.
void putClef(Score& score, int staff, Moment at, Clef clef)
{
    if (at.bar >= score.barCount())
        return;
    Bar copy = score.bar(staff, at.bar);
    std::erase_if(copy.clefs, [&](const ClefChange& c) { return c.at == at.offset; });
    copy.clefs.push_back({at.offset, clef});
    std::ranges::sort(copy.clefs, {}, &ClefChange::at);
    setBar(score, staff, at.bar, std::move(copy));
}

// Applies `change` to the event at a moment.
void changeEvent(Score& score, int staff, int voice, Moment at, const std::function<void(Event&)>& change)
{
    Bar copy = score.bar(staff, at.bar);
    Fraction t;
    for (Event& event : copy.voices[size_t(voice)].events) {
        const Fraction length = event.length();
        if (t == at.offset) {
            change(event);
            sortNotes(event);
        }
        t += length;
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

// The voices that a range is about.
std::vector<int> voicesOf(const Range& range, int count)
{
    if (range.voice)
        return {*range.voice};
    std::vector<int> out;
    for (int voice = 0; voice < count; ++voice)
        out.push_back(voice);
    return out;
}

// Empties the notes of a triplet that start in a stretch of its bar.
void clearInTriplet(Score& score, int staff, int voice, int bar, Fraction start, Fraction end)
{
    InTriplet in = *findTriplet(score, staff, voice, {bar, start});
    const Fraction from = in.triplet().start;
    for (Piece& part : in.triplet().inner) {
        const Fraction at = from + part.start * in.triplet().ratio();
        if (at >= start && at < end)
            part = Piece{part.start, part.length, {}, part.duration};
    }
    setVoice(score, staff, voice, bar, in.pieces);
}

} // namespace

Event continuation(Event event)
{
    event.id = 0;
    for (Note& note : event.notes)
        note.id = 0;
    event.articulations &= tremolos | atTheEnd;
    std::erase_if(event.lifts, [&](const auto& lift) { return !(event.articulations & lift.first); });
    event.slurStart = false;
    event.lyric.clear();
    event.lyricLift = 0;
    event.verses.clear();
    event.fingering.clear();
    event.fingeringLift = 0;
    event.ornamentAbove.reset();
    event.ornamentBelow.reset();
    event.graces.clear();
    return event;
}

Event beginning(Event event)
{
    for (Note& note : event.notes)
        note.tiedToNext = true;
    event.slurEnd = false;
    event.articulations &= ~atTheEnd;
    std::erase_if(event.lifts, [](const auto& lift) { return lift.first & atTheEnd; });
    return event;
}

Score withBarCount(const Score& score, int count)
{
    if (count <= score.barCount())
        return score;
    Score out = score;
    out.barInfo.resize(count, score.barInfo.back().plain());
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
    write(out, staff, voice, at, {0, length, newEvent(notes)});
    repair(out, staff, voice, at.bar - 1, advance(out, at, length).bar);
    return out;
}

std::optional<Written> writeNote(const Score& score, int staff, int voice, Moment at, Duration duration,
                                 int tuplet, const std::vector<NewNote>& notes)
{
    Written out{withBarCount(score, at.bar + 1), at};
    const auto finish = [&] {
        repair(out.score, staff, voice, at.bar - 1, out.end.bar);
        return out;
    };
    Event event = newEvent(notes);
    Fraction length = writable(duration.length());
    const Fraction ratio = tuplet ? Fraction(normalCount(tuplet), tuplet) : Fraction(1);
    const Fraction room = Duration{duration.value, 0}.length() * Fraction(tuplet ? normalCount(tuplet) : 1);
    if (const auto in = findTriplet(out.score, staff, voice, at)) {
        const Piece& old = in->pieces[in->index];
        const bool atStart = in->at == Fraction(0);
        // At the start of one, a triplet of another size or a normal note takes its place.
        if (!atStart || (tuplet == old.event.tupletNotes && old.length == room)) {
            const Fraction part = std::min(length, in->written() - in->at);
            const Moment next = advance(out.score, {at.bar, old.start}, old.length);
            length = tuplet == old.event.tupletNotes ? length - part : Fraction(0); // another note stops here
            writeInTriplet(out.score, staff, voice, at.bar, *in, part,
                           length > Fraction(0) ? beginning(event) : event);
            out.end = advance(out.score, at, part * old.ratio());
            if (length == Fraction(0))
                return finish();
            // The rest of it starts the next triplet.
            event = continuation(event);
            out.end = next;
            out.score = withBarCount(out.score, next.bar + 1);
        }
    }
    if (!tuplet) {
        write(out.score, staff, voice, at, {0, length, std::move(event)});
        out.end = advance(out.score, at, length);
        return finish();
    }
    // At the end of a bar the triplet may have to be shorter than usual.
    const Moment start{out.end.bar, roundedDown(out.end.offset)};
    const Fraction left = out.score.barInfo[start.bar].length() - start.offset;
    Fraction whole = room;
    while (whole > left)
        whole = whole / Fraction(2);
    const Fraction written = whole / ratio;
    if (written < length || !written.isMultipleOf(finest))
        return std::nullopt;
    std::vector<Piece> inner{{0, length, std::move(event)}};
    if (written > length)
        inner.push_back({length, written - length});
    write(out.score, staff, voice, start, {0, whole, groupEvent(tuplet), {}, std::move(inner)});
    out.end = advance(out.score, start, length * ratio);
    return finish();
}

Score withLength(const Score& score, int staff, int voice, Moment at, Duration duration)
{
    Score out = score;
    Event event;
    if (const Event* old = eventAt(score, staff, voice, at, &at.offset))
        event = *old;
    for (Note& note : event.notes)
        note.tiedToNext = false;
    if (const auto in = findTriplet(score, staff, voice, at))
        writeInTriplet(out, staff, voice, at.bar, *in, duration.length(), std::move(event));
    else
        write(out, staff, voice, at, {0, duration.length(), std::move(event)});
    repair(out, staff, voice, at.bar - 1, advance(out, at, duration.length()).bar);
    return out;
}

std::optional<Score> toggleTriplet(const Score& score, int staff, int voice, Moment at, int notes)
{
    Score out = score;
    if (auto in = findTriplet(score, staff, voice, at)) {
        Piece& triplet = in->triplet();
        const Moment start{at.bar, triplet.start};
        const int old = triplet.event.tupletNotes;
        Event first = triplet.inner.front().event;
        for (Note& note : first.notes)
            note.tiedToNext = false;
        triplet = Piece{triplet.start, triplet.length, std::move(first)};
        setVoice(out, staff, voice, at.bar, in->pieces);
        repair(out, staff, voice, at.bar - 1, at.bar);
        return old == notes ? std::optional(out) : toggleTriplet(out, staff, voice, start, notes);
    }
    const Event* event = eventAt(score, staff, voice, at);
    if (!event || event->duration.dots)
        return std::nullopt;
    const Fraction length = event->length();
    const Fraction part = length / Fraction(normalCount(notes)); // one of the new notes, as written
    if (part < finest)
        return std::nullopt;
    Event first = *event;
    for (Note& note : first.notes)
        note.tiedToNext = false;
    std::vector<Piece> inner{{0, part, std::move(first)}};
    for (int i = 1; i < notes; ++i)
        inner.push_back({part * Fraction(i), part});
    write(out, staff, voice, at, {0, length, groupEvent(notes), {}, std::move(inner)});
    repair(out, staff, voice, at.bar - 1, at.bar);
    return out;
}

Range wholeTriplets(const Score& score, Range range)
{
    for (bool changed = true; changed;) {
        changed = false;
        for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
            for (int voice : voicesOf(range, maxVoices)) {
                const auto first = tripletAt(score, staff, voice, range.start);
                if (first && first->first < range.start.offset) {
                    range.start.offset = first->first;
                    changed = true;
                }
                const auto last = tripletAt(score, staff, voice, range.end);
                if (last && last->first < range.end.offset) {
                    range.end = advance(score, {range.end.bar, last->second}, 0);
                    changed = true;
                }
            }
        }
    }
    // The range can come from a triplet in a voice that is not copied.
    range.start.offset = roundedDown(range.start.offset);
    range.end = advance(score, {range.end.bar, roundedUp(range.end.offset)}, 0);
    return range;
}

Moment pastePlace(const Score& score, int staff, int moreStaves, std::optional<int> voice, Moment to)
{
    const int last = std::min(staff + moreStaves, score.staffCount() - 1);
    const Moment start = wholeTriplets(score, {staff, to, {score.barCount(), 0}, last - staff, voice}).start;
    return {start.bar, roundedDown(start.offset)};
}

Score copyRange(const Score& score, const Range& source, int toStaff, Moment to, std::optional<int> toVoice)
{
    return pasteRange(score, score, source, toStaff, to, toVoice);
}

Score pasteRange(const Score& score, const Score& from, const Range& wanted, int toStaff, Moment to,
                 std::optional<int> toVoice)
{
    Score out = score;
    Range source = wanted;
    source.end = std::min(source.end, Moment{from.barCount(), 0});
    if (source.start >= source.end)
        return out;
    source = wholeTriplets(from, source);
    const std::optional<int> target = source.voice ? std::optional(toVoice.value_or(*source.voice)) : std::nullopt;
    to = pastePlace(score, toStaff, source.moreStaves, target, to);
    const Fraction total = distance(from, source.start, source.end);
    for (int i = 0; i <= source.moreStaves && toStaff + i < score.staffCount(); ++i) {
        const int staff = source.staff + i;
        const auto copy = [&](int voice, int into) {
            writeAll(out, toStaff + i, into, to, collect(from, staff, voice, source.start, source.end, false));
            repair(out, toStaff + i, into, to.bar - 1, advance(out, to, total).bar);
        };
        if (target) {
            copy(*source.voice, *target);
            continue;
        }
        int voices = voiceCount(from, staff, source.start.bar, source.end.bar);
        // Voices that only exist at the destination are overwritten with rests.
        voices = std::max(voices, voiceCount(score, toStaff + i, to.bar, advance(score, to, total).bar));
        for (int voice = 0; voice < voices; ++voice)
            copy(voice, voice);
        setMarks(out, toStaff + i, to, advance(out, to, total), marksIn(from, staff, source.start, source.end));
    }
    return out;
}

Score clearRange(const Score& score, const Range& range)
{
    Score out = score;
    const Moment end = std::min(range.end, Moment{score.barCount(), 0});
    if (range.start >= end)
        return out;
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int voice : voicesOf(range, voiceCount(score, staff, range.start.bar, end.bar))) {
            // Triplets at the edges can be in it for a part.
            Moment from = range.start;
            Moment to = end;
            if (const auto first = tripletAt(score, staff, voice, from); first && first->first < from.offset) {
                const Moment stop{from.bar, first->second};
                clearInTriplet(out, staff, voice, from.bar, from.offset, to < stop ? to.offset : first->second);
                from = std::min(to, advance(score, stop, 0));
            }
            if (const auto last = tripletAt(score, staff, voice, to); from < to && last && last->first < to.offset) {
                clearInTriplet(out, staff, voice, to.bar, last->first, to.offset);
                to.offset = last->first;
            }
            // An edge can also come from a triplet in another voice.
            from.offset = roundedDown(from.offset);
            to.offset = roundedUp(to.offset);
            if (from < to)
                write(out, staff, voice, from, {0, distance(score, from, to)});
            repair(out, staff, voice, range.start.bar - 1, end.bar);
        }
        if (!range.voice)
            setMarks(out, staff, range.start, end, {});
    }
    return out;
}

Score insertBars(const Score& score, int bar, int count)
{
    Score out = score;
    BarInfo info = score.barInfo[std::min(bar, score.barCount() - 1)].plain();
    // In the middle of an ending they belong to it.
    if (bar > 0 && bar < score.barCount() && score.barInfo[bar - 1].endings == score.barInfo[bar].endings && !score.barInfo[bar - 1].repeatEnd)
        info.endings = score.barInfo[bar].endings;
    out.barInfo.insert(out.barInfo.begin() + bar, size_t(count), info);
    if (bar == 0) {
        std::swap(out.barInfo[0].tempo, out.barInfo[size_t(count)].tempo);
        std::swap(out.barInfo[0].tempoText, out.barInfo[size_t(count)].tempoText);
        std::swap(out.barInfo[0].tempoLift, out.barInfo[size_t(count)].tempoLift);
    }
    const auto emptyBar = std::make_shared<const Bar>();
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*out.staves[staff]);
        copy->bars.insert(copy->bars.begin() + bar, size_t(count), emptyBar);
        out.staves[staff] = std::move(copy);
        // The first clef stays at the start of the staff.
        if (const Clef clef = score.clefAt(staff, {0, 0}); bar == 0 && clef != out.clefAt(staff, {0, 0})) {
            putClef(out, staff, {0, 0}, clef);
            dropNeedlessClefs(out, staff);
        }
        for (int voice = 0; bar > 0 && voice < voiceCount(out, staff, bar - 1, bar - 1); ++voice)
            repair(out, staff, voice, bar - 1, bar - 1);
    }
    return out;
}

Score removeBars(const Score& score, int first, int end)
{
    end = std::min(end, score.barCount());
    if (first <= 0 && end >= score.barCount()) {
        Score one = clearRange(removeBars(score, 1, end), {0, {0, 0}, {1, 0}, score.staffCount() - 1});
        BarInfo& info = one.barInfo[0];
        const BarInfo old = std::exchange(info, info.plain());
        info.tempo = old.tempo;
        info.tempoText = old.tempoText;
        info.tempoLift = old.tempoLift;
        info.rehearsal = old.rehearsal;
        info.rehearsalLift = old.rehearsalLift;
        info.text = old.text;
        info.textLift = old.textLift;
        return one;
    }
    if (first >= end)
        return score;
    Score out = score;
    // The music after them keeps its tempo.
    if (end < score.barCount() && score.tempoAt(end) != (first > 0 ? score.tempoAt(first - 1) : 0)) {
        int from = end;
        while (score.barInfo[from].tempo <= 0)
            --from;
        out.barInfo[end].tempo = score.barInfo[from].tempo;
        out.barInfo[end].tempoText = score.barInfo[from].tempoText;
        out.barInfo[end].tempoLift = score.barInfo[from].tempoLift;
    }
    out.barInfo.erase(out.barInfo.begin() + first, out.barInfo.begin() + end);
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*out.staves[staff]);
        copy->bars.erase(copy->bars.begin() + first, copy->bars.begin() + end);
        out.staves[staff] = std::move(copy);
        // Nor does it change its clef.
        if (end < score.barCount()) {
            if (const Clef clef = score.clefAt(staff, {end, 0}); clef != out.clefAt(staff, {first, 0}))
                putClef(out, staff, {first, 0}, clef);
            dropNeedlessClefs(out, staff);
        }
        for (int voice = 0; voice < voiceCount(score, staff, 0, score.barCount()); ++voice)
            repair(out, staff, voice, first - 1, first - 1);
    }
    return out;
}

Score withKey(const Score& score, int first, int end, int fifths)
{
    Score out = score;
    for (int bar = first; bar < end; ++bar)
        out.barInfo[bar].fifths = fifths;
    return out;
}

Score withTime(const Score& score, int first, int end, int beats, int beatUnit)
{
    const Fraction newLength(beats, beatUnit);
    if (first == 0 && score.barInfo[0].pickup && score.barInfo[0].length() < newLength) {
        // The pickup bar stays as it is, and the barlines after it move.
        Score out = score;
        out.barInfo[0].beats = beats;
        out.barInfo[0].beatUnit = beatUnit;
        return end > 1 ? withTime(out, 1, end, beats, beatUnit) : out;
    }
    // Empty bars at the end keep their number, so that a blank score stays the same size.
    int lastUsed = first;
    for (int bar = first; bar < end; ++bar) {
        for (int staff = 0; staff < score.staffCount(); ++staff) {
            if (!score.bar(staff, bar).marks.empty() || !score.bar(staff, bar).clefs.empty())
                lastUsed = bar + 1;
            for (const Voice& voice : score.bar(staff, bar).voices) {
                if (!voice.events.empty())
                    lastUsed = bar + 1;
            }
        }
    }
    const Fraction music = distance(score, {first, 0}, {lastUsed, 0});
    const Fraction bars = music / newLength;
    const int needed = int((bars.num() + bars.den() - 1) / bars.den());
    const int count = needed + end - lastUsed;

    Score out = score;
    std::vector<BarInfo> infos(size_t(count), score.barInfo[first].plain());
    for (int i = 0; i < count; ++i) {
        // A key change inside the stretch stays at the music where it was.
        const Moment old = advance(score, {first, 0}, newLength * Fraction(i));
        infos[i].fifths = score.barInfo[std::min(old.bar, end - 1)].fifths;
        infos[i].beats = beats;
        infos[i].beatUnit = beatUnit;
    }
    for (int bar = first; bar < end; ++bar) {
        // Tempo and rehearsal marks go to the bar that their music is in now.
        const Fraction place = distance(score, {first, 0}, {bar, 0}) / newLength;
        BarInfo& info = infos[size_t(std::min<int64_t>(place.num() / place.den(), count - 1))];
        const BarInfo& old = score.barInfo[bar];
        if (old.tempo > 0) {
            info.tempo = old.tempo;
            info.tempoText = old.tempoText;
            info.tempoLift = old.tempoLift;
        }
        if (old.rehearsal && !info.rehearsal) {
            info.rehearsal = true;
            info.rehearsalLift = old.rehearsalLift;
        }
        if (!old.text.empty()) {
            if (info.text.empty())
                info.textLift = old.textLift;
            info.text += (info.text.empty() ? "" : " ") + old.text;
        }
        info.repeatStart = info.repeatStart || old.repeatStart;
        info.signs |= old.signs & unsigned(Segno | Coda);
        // What stands at the end of a bar goes to the bar that this moment is in the end of.
        const Fraction stop = distance(score, {first, 0}, {bar + 1, 0}) / newLength;
        const int64_t stopBar = std::min<int64_t>((stop.num() + stop.den() - 1) / stop.den() - 1, count - 1);
        BarInfo& last = infos[size_t(stopBar)];
        last.repeatEnd = std::max(last.repeatEnd, old.repeatEnd);
        last.signs |= old.signs & unsigned(ToCoda | Fine);
        if (old.jump != Jump::None)
            last.jump = old.jump;
        for (int64_t i = std::min<int64_t>(place.num() / place.den(), count - 1); old.endings && i <= stopBar; ++i)
            infos[size_t(i)].endings = old.endings;
    }
    out.barInfo.erase(out.barInfo.begin() + first, out.barInfo.begin() + end);
    out.barInfo.insert(out.barInfo.begin() + first, infos.begin(), infos.end());
    const auto emptyBar = std::make_shared<const Bar>();
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*score.staves[staff]);
        copy->bars.erase(copy->bars.begin() + first, copy->bars.begin() + end);
        copy->bars.insert(copy->bars.begin() + first, size_t(count), emptyBar);
        out.staves[staff] = std::move(copy);

        const Moment musicEnd{lastUsed, 0};
        for (int voice = 0; voice < voiceCount(score, staff, first, lastUsed - 1); ++voice) {
            writeAll(out, staff, voice, {first, 0}, collect(score, staff, voice, {first, 0}, musicEnd, true));
            repair(out, staff, voice, first - 1, first + count);
        }
        setMarks(out, staff, {first, 0}, {first + count, 0}, marksIn(score, staff, {first, 0}, musicEnd));
        for (int bar = first; bar < end; ++bar) {
            for (const ClefChange& c : score.bar(staff, bar).clefs)
                putClef(out, staff, advance(out, {first, 0}, distance(score, {first, 0}, {bar, c.at})), c.clef);
        }
    }
    return out;
}

Score withClef(const Score& score, int staff, Moment at, std::optional<Moment> end, std::optional<Clef> clef)
{
    Score out = score;
    const Clef after = end ? score.clefAt(staff, *end) : Clef::Treble;
    const int lastBar = std::min(end ? end->bar : at.bar, score.barCount() - 1);
    for (int bar = at.bar; bar <= lastBar; ++bar) {
        const auto replaced = [&](const ClefChange& c) {
            const Moment m{bar, c.at};
            return end ? m >= at && m < *end : m == at;
        };
        Bar copy = out.bar(staff, bar);
        if (std::erase_if(copy.clefs, replaced))
            setBar(out, staff, bar, std::move(copy));
    }
    if (clef)
        putClef(out, staff, at, *clef);
    if (end && *end < Moment{score.barCount(), 0} && out.clefAt(staff, *end) != after)
        putClef(out, staff, *end, after);
    dropNeedlessClefs(out, staff);
    return out;
}

std::optional<Score> withPickup(const Score& score, Fraction length)
{
    const bool exists = score.barInfo[0].pickup;
    if (length <= Fraction(0) && !exists)
        return score;
    Score out = exists ? score : insertBars(score, 0, 1);
    BarInfo& info = out.barInfo[0];
    const Fraction old = exists ? info.length() : Fraction(0);
    bool isEmpty = true;
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        const Bar& bar = out.bar(staff, 0);
        isEmpty = isEmpty && bar.marks.empty() && std::ranges::all_of(bar.voices, [](const Voice& v) {
            return std::ranges::all_of(v.events, &Event::isRest);
        });
    }
    if (length <= Fraction(0)) {
        if (isEmpty && out.barCount() > 1) {
            const std::string text = info.tempoText;
            const bool rehearsal = info.rehearsal;
            const int lift = info.rehearsalLift;
            const std::string words = info.text;
            const int textLift = info.textLift;
            out = removeBars(out, 0, 1);
            if (out.barInfo[0].tempoText.empty())
                out.barInfo[0].tempoText = text;
            if (rehearsal && !out.barInfo[0].rehearsal) {
                out.barInfo[0].rehearsal = true;
                out.barInfo[0].rehearsalLift = lift;
            }
            if (!words.empty() && out.barInfo[0].text.empty()) {
                out.barInfo[0].text = words;
                out.barInfo[0].textLift = textLift;
            }
            return out;
        }
        length = info.fullLength(); // it becomes a whole bar that starts with rests
    }
    if (length > info.fullLength())
        return std::nullopt;
    const bool full = length == info.fullLength();
    info.pickup = !full;
    info.shorter = full ? Fraction(0) : length;
    if (!exists)
        return out;
    const Fraction shift = length - old; // how far the music moves to the right
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        Bar bar = score.bar(staff, 0);
        for (Mark& mark : bar.marks) {
            mark.at += shift;
            if (mark.at < Fraction(0))
                return std::nullopt;
        }
        for (ClefChange& c : bar.clefs)
            c.at = c.at == Fraction(0) ? c.at : std::max(Fraction(0), c.at + shift);
        // Of those that end up at the start, the last one counts.
        while (bar.clefs.size() > 1 && bar.clefs[1].at == Fraction(0))
            bar.clefs.erase(bar.clefs.begin());
        for (size_t v = 0; v < bar.voices.size(); ++v) {
            if (bar.voices[v].events.empty())
                continue;
            std::vector<Piece> pieces;
            if (shift > Fraction(0))
                pieces.push_back({0, shift});
            for (Piece piece : piecesOf(bar.voices[v], old)) {
                piece.start += shift;
                if (piece.start < Fraction(0)) {
                    if (!piece.event.isRest() || !piece.inner.empty())
                        return std::nullopt; // there is no room for this note any more
                    if (piece.end() <= Fraction(0))
                        continue;
                    piece = {0, piece.end()};
                }
                pieces.push_back(std::move(piece));
            }
            bar.voices[v] = voiceFrom(pieces, info, out.nextId);
        }
        setBar(out, staff, 0, std::move(bar));
    }
    return out;
}

Score withoutBrokenTies(const Score& score)
{
    Score out = score;
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        for (int voice = 0; voice < voiceCount(score, staff, 0, score.barCount()); ++voice)
            repair(out, staff, voice, 0, score.barCount());
    }
    return out;
}

std::optional<Score> toggleTie(const Score& score, int staff, int voice, Moment at)
{
    const Event* event = eventAt(score, staff, voice, at);
    const auto next = nextMoment(score, staff, voice, at);
    const Event* after = next ? eventAt(score, staff, voice, *next) : nullptr;
    if (!event || !after)
        return std::nullopt;
    const bool tied = isTiedOnward(event);
    bool possible = tied;
    Score out = score;
    changeEvent(out, staff, voice, at, [&](Event& e) {
        for (Note& note : e.notes) {
            const bool shared = std::ranges::any_of(after->notes, [&](const Note& n) { return n.content == note.content; });
            note.tiedToNext = shared && !tied;
            possible = possible || shared;
        }
    });
    if (!possible)
        return std::nullopt;
    return out;
}

Score mapPitches(const Score& score, const Range& range,
                 const std::function<Pitch(const Pitch&, const BarInfo&)>& change)
{
    Score out = score;
    const int lastBar = std::min(range.end.bar, score.barCount() - 1);
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int bar = range.start.bar; bar <= lastBar; ++bar) {
            Bar copy = score.bar(staff, bar);
            bool changed = false;
            for (size_t v = 0; v < copy.voices.size(); ++v) {
                if (range.voice && *range.voice != int(v))
                    continue;
                Fraction t;
                for (Event& event : copy.voices[v].events) {
                    const Moment at{bar, t};
                    t += event.length();
                    if (at < range.start || at >= range.end || event.isRest())
                        continue;
                    for (Note& note : event.notes)
                        note.content = change(note.pitch(), score.barInfo[bar]);
                    for (Grace& grace : event.graces) {
                        for (Note& note : grace.notes)
                            note.content = change(note.pitch(), score.barInfo[bar]);
                    }
                    sortNotes(event);
                    changed = true;
                }
            }
            if (changed)
                setBar(out, staff, bar, std::move(copy));
        }
        for (int voice = 0; voice < voiceCount(score, staff, range.start.bar, lastBar); ++voice)
            dropDanglingTies(out, staff, voice, range.start.bar - 1, lastBar);
    }
    return out;
}

Score mapNotes(const Score& score, const Range& range, const std::function<void(Event&, int voice, Moment)>& change)
{
    Score out = score;
    const int lastBar = std::min(range.end.bar, score.barCount() - 1);
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int bar = range.start.bar; bar <= lastBar; ++bar) {
            Bar copy = score.bar(staff, bar);
            bool changed = false;
            for (int voice = 0; voice < int(copy.voices.size()); ++voice) {
                if (range.voice && *range.voice != voice)
                    continue;
                Fraction t;
                for (Event& event : copy.voices[size_t(voice)].events) {
                    const Moment at{bar, t};
                    t += event.length();
                    if (at < range.start || at >= range.end || event.isRest())
                        continue;
                    change(event, voice, at);
                    changed = true;
                }
            }
            if (changed)
                setBar(out, staff, bar, std::move(copy));
        }
        for (int voice = 0; voice < voiceCount(score, staff, 0, score.barCount()); ++voice)
            dropBrokenSlurs(out, staff, voice);
    }
    return out;
}

Score mapMarks(const Score& score, int staff, int bar, const std::function<void(std::vector<Mark>&)>& change)
{
    Score out = score;
    std::vector<Mark> marks = score.bar(staff, bar).marks;
    change(marks);
    setMarks(out, staff, {bar, 0}, {bar + 1, 0}, marks);
    return out;
}

Score mapTiedEvent(const Score& score, int staff, int voice, Moment at,
                   const std::function<Pitch(const Pitch&, int bar)>& change)
{
    Score out = score;
    // Every part gets the same spelling, also where the key changes in between.
    std::vector<std::pair<Pitch, Pitch>> changed;
    for (const Moment& m : tiedChain(score, staff, voice, at)) {
        changeEvent(out, staff, voice, m, [&](Event& event) {
            for (Note& note : event.notes) {
                const Pitch old = note.pitch();
                auto known = std::ranges::find(changed, old, [](const auto& c) { return c.first; });
                if (known == changed.end())
                    known = changed.insert(changed.end(), {old, change(old, m.bar)});
                note.content = known->second;
            }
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

int alterInForce(const Score& score, int staff, Moment at, int writtenDiatonic)
{
    int alter = 0;
    if (score.barCount() > 0)
        alter = keyAlter(score.writtenFifths(staff, at.bar), Pitch::stepOf(writtenDiatonic));
    if (at.bar >= score.barCount())
        return alter;
    Fraction latest(-1);
    for (const Voice& voice : score.bar(staff, at.bar).voices) {
        Fraction t;
        for (const Event& event : voice.events) {
            if (t >= at.offset)
                break;
            const auto look = [&](const Note& note) {
                const Pitch written = score.written(staff, at.bar, note.pitch());
                if (written.diatonic() == writtenDiatonic && t >= latest) {
                    alter = written.alter;
                    latest = t;
                }
            };
            for (const Grace& grace : event.graces)
                std::ranges::for_each(grace.notes, look);
            std::ranges::for_each(event.notes, look);
            t += event.length();
        }
    }
    return alter;
}

} // namespace toccata
