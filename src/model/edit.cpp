#include "model/edit.h"

#include <algorithm>
#include <iterator>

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
std::vector<Duration> splitOnBeat(Fraction start, Fraction length, const BarInfo& info)
{
    std::vector<Duration> out;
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
        return {Piece{0, barLength, {}, 0, {}}};
    std::vector<Piece> out;
    Fraction t;
    for (const Event& event : voice.events) {
        out.push_back({t, event.duration.length(), event.notes, event.id, event.duration});
        t += event.duration.length();
    }
    return out;
}

Voice voiceFrom(const std::vector<Piece>& pieces, const BarInfo& info, Id& nextId)
{
    Voice voice;
    if (pieces.size() == 1 && pieces[0].notes.empty() && pieces[0].length == info.length())
        return voice;
    for (const Piece& piece : pieces) {
        std::vector<Duration> parts;
        const auto single = piece.duration ? piece.duration : Duration::fromLength(piece.length);
        if (single && (piece.duration || !piece.notes.empty()))
            parts = {*single};
        else
            parts = splitOnBeat(piece.start, piece.length, info);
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
    copy.voices[voice] = voiceFrom(result, score.barInfo[bar], score.nextId);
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

// Copies one voice of one staff from `from` into `out`.
void copyVoice(Score& out, const Score& from, int fromStaff, int voice, Moment at, Fraction left, int toStaff, Moment to)
{
    const int firstBar = to.bar;
    while (left > Fraction(0)) {
        Fraction start;
        const Event* event = eventAt(from, fromStaff, voice, at, &start);
        Fraction length = event ? start + event->duration.length() - at.offset
                                : from.barInfo[at.bar].length() - at.offset;
        length = std::min(length, left);
        write(out, toStaff, voice, to, length, event ? event->notes : std::vector<Note>{});
        at = advance(from, at, length);
        to = advance(out, to, length);
        left -= length;
    }
    dropDanglingTies(out, toStaff, voice, firstBar - 1, to.bar);
}

int voiceCount(const Score& score, int staff, int firstBar, int lastBar)
{
    int voices = 1;
    for (int bar = firstBar; bar < score.barCount() && bar <= lastBar; ++bar)
        voices = std::max(voices, int(score.bar(staff, bar).voices.size()));
    return voices;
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
    return pasteRange(score, score, source, toStaff, to);
}

Score pasteRange(const Score& score, const Score& from, const Range& source, int toStaff, Moment to)
{
    Score out = score;
    const Moment sourceEnd = std::min(source.end, Moment{from.barCount(), 0});
    if (source.start >= sourceEnd)
        return out;
    const Fraction total = distance(from, source.start, sourceEnd);
    for (int i = 0; i <= source.moreStaves && toStaff + i < score.staffCount(); ++i) {
        const int staff = source.staff + i;
        int voices = voiceCount(from, staff, source.start.bar, sourceEnd.bar);
        // Voices that only exist at the destination are overwritten with rests.
        voices = std::max(voices, voiceCount(score, toStaff + i, to.bar, advance(score, to, total).bar));
        for (int voice = 0; voice < voices; ++voice)
            copyVoice(out, from, staff, voice, source.start, total, toStaff + i, to);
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
        for (int voice = 0; voice < voiceCount(score, staff, range.start.bar, end.bar); ++voice) {
            write(out, staff, voice, range.start, distance(score, range.start, end), {});
            dropDanglingTies(out, staff, voice, range.start.bar - 1, end.bar);
        }
    }
    return out;
}

Score insertBars(const Score& score, int bar, int count)
{
    Score out = score;
    const BarInfo info = score.barInfo[std::min(bar, score.barCount() - 1)];
    out.barInfo.insert(out.barInfo.begin() + bar, size_t(count), info);
    const auto emptyBar = std::make_shared<const Bar>();
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*out.staves[staff]);
        copy->bars.insert(copy->bars.begin() + bar, size_t(count), emptyBar);
        out.staves[staff] = std::move(copy);
        for (int voice = 0; bar > 0 && voice < voiceCount(out, staff, bar - 1, bar - 1); ++voice)
            dropDanglingTies(out, staff, voice, bar - 1, bar - 1);
    }
    return out;
}

Score removeBars(const Score& score, int first, int end)
{
    if (first <= 0 && end >= score.barCount())
        return clearRange(removeBars(score, 1, end), {0, {0, 0}, {1, 0}, score.staffCount() - 1});
    if (first >= end)
        return score;
    Score out = score;
    out.barInfo.erase(out.barInfo.begin() + first, out.barInfo.begin() + end);
    for (int staff = 0; staff < out.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*out.staves[staff]);
        copy->bars.erase(copy->bars.begin() + first, copy->bars.begin() + end);
        out.staves[staff] = std::move(copy);
        for (int voice = 0; first > 0 && voice < voiceCount(out, staff, first - 1, first - 1); ++voice)
            dropDanglingTies(out, staff, voice, first - 1, first - 1);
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
    // Empty bars at the end keep their number, so that a blank score stays the same size.
    int lastUsed = first;
    for (int bar = first; bar < end; ++bar) {
        for (int staff = 0; staff < score.staffCount(); ++staff) {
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
    std::vector<BarInfo> infos(size_t(count), score.barInfo[first]);
    for (int i = 0; i < count; ++i) {
        // A key change inside the stretch stays at the music where it was.
        const Moment old = advance(score, {first, 0}, newLength * Fraction(i));
        infos[i].fifths = score.barInfo[std::min(old.bar, end - 1)].fifths;
        infos[i].beats = beats;
        infos[i].beatUnit = beatUnit;
    }
    out.barInfo.erase(out.barInfo.begin() + first, out.barInfo.begin() + end);
    out.barInfo.insert(out.barInfo.begin() + first, infos.begin(), infos.end());
    const auto emptyBar = std::make_shared<const Bar>();
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        auto copy = std::make_shared<Staff>(*score.staves[staff]);
        copy->bars.erase(copy->bars.begin() + first, copy->bars.begin() + end);
        copy->bars.insert(copy->bars.begin() + first, size_t(count), emptyBar);
        out.staves[staff] = std::move(copy);

        for (int voice = 0; voice < voiceCount(score, staff, first, lastUsed - 1); ++voice) {
            Moment at{first, 0};
            Moment to{first, 0};
            while (at < Moment{lastUsed, 0}) {
                const Event* event = eventAt(score, staff, voice, at);
                std::vector<Note> notes = event ? event->notes : std::vector<Note>{};
                Fraction length = event ? event->duration.length() : score.barInfo[at.bar].length();
                at = advance(score, at, length);
                // Join what was only split because of an old barline.
                while (event && !event->isRest() && at.offset == Fraction(0) && at < Moment{lastUsed, 0}) {
                    const Event* next = eventAt(score, staff, voice, at);
                    const bool joined = next && next->notes.size() == notes.size()
                        && std::ranges::equal(notes, next->notes, [](const Note& a, const Note& b) {
                               return a.tiedToNext && a.content == b.content;
                           });
                    if (!joined)
                        break;
                    notes = next->notes;
                    length += next->duration.length();
                    at = advance(score, at, next->duration.length());
                    event = next;
                }
                write(out, staff, voice, to, length, notes);
                to = advance(out, to, length);
            }
            dropDanglingTies(out, staff, voice, first - 1, first + count);
        }
    }
    return out;
}

Score withoutBrokenTies(const Score& score)
{
    Score out = score;
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        for (int voice = 0; voice < voiceCount(score, staff, 0, score.barCount()); ++voice)
            dropDanglingTies(out, staff, voice, 0, score.barCount());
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
            for (Voice& voice : copy.voices) {
                Fraction t;
                for (Event& event : voice.events) {
                    const Moment at{bar, t};
                    t += event.duration.length();
                    if (at < range.start || at >= range.end || event.isRest())
                        continue;
                    for (Note& note : event.notes)
                        note.content = change(note.pitch(), score.barInfo[bar]);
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
