#include "model/notation.h"

#include "model/edit.h"
#include "model/instruments.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
#include <utility>

namespace toccata {
namespace {

// The length of a note name with its sharps or flats at the start of a text, or 0.
size_t noteNameLength(const std::string& text)
{
    if (text.empty() || text[0] < 'A' || text[0] > 'G')
        return 0;
    size_t n = 1;
    while (n < text.size() && n < 3 && (text[n] == '#' || text[n] == 'b'))
        ++n;
    return n;
}

void removeMarks(std::vector<Mark>& marks, Fraction at, bool (*which)(const Mark&))
{
    std::erase_if(marks, [&](const Mark& m) { return m.at == at && which(m); });
}

void renumber(Score& score)
{
    const auto baseName = [](const Instrument& i) {
        const Instrument* known = instrumentById(i.id);
        const std::string base = known ? known->name : i.name;
        // A name that the user chose stays.
        const bool usual = i.name == base
            || (i.name.starts_with(base + " ") && i.name.find_first_not_of("0123456789", base.size() + 1) == std::string::npos);
        return usual ? base : std::string();
    };
    std::map<std::string, std::vector<Id>> parts;
    for (const StaffPtr& staff : score.staves) {
        std::vector<Id>& ids = parts[baseName(staff->instrument)];
        if (std::ranges::find(ids, staff->part) == ids.end())
            ids.push_back(staff->part);
    }
    for (StaffPtr& staff : score.staves) {
        const std::string base = baseName(staff->instrument);
        if (base.empty())
            continue;
        const std::vector<Id>& ids = parts[base];
        const auto number = std::ranges::find(ids, staff->part) - ids.begin() + 1;
        const std::string name = ids.size() > 1 ? base + " " + std::to_string(number) : base;
        if (name == staff->instrument.name)
            continue;
        auto copy = std::make_shared<Staff>(*staff);
        copy->instrument.name = name;
        staff = std::move(copy);
    }
}

} // namespace

std::vector<Moment> sungNotes(const Score& score, int staff, int voice, Moment at, size_t most)
{
    std::vector<Moment> out;
    bool tied = false;
    if (const auto before = previousMoment(score, staff, voice, at)) {
        const Event* event = eventAt(score, staff, voice, *before);
        tied = event && std::ranges::any_of(event->notes, &Note::tiedToNext);
    }
    for (std::optional<Moment> next = at; next && out.size() < most; next = nextMoment(score, staff, voice, *next)) {
        const Event* event = eventAt(score, staff, voice, *next);
        // Starting on the later part of a tie means that note.
        if (event && !event->isRest() && (!tied || *next == at))
            out.push_back(*next);
        tied = event && std::ranges::any_of(event->notes, &Note::tiedToNext);
    }
    return out;
}

std::vector<std::string> syllablesOf(const std::string& text)
{
    std::vector<std::string> out;
    std::string now;
    const auto finish = [&] {
        if (now == "~")
            now.clear(), out.emplace_back(); // a note without a syllable
        else if (!now.empty())
            out.push_back(std::exchange(now, {}));
    };
    for (char c : text) {
        if (c == ' ' || c == '\n' || c == '\t' || c == '\r') {
            finish();
        } else if (c == '_') {
            finish();
            out.push_back("_");
        } else if (c == '-') {
            if (!now.empty())
                now += c;
            finish();
        } else {
            now += c;
        }
    }
    finish();
    return out;
}

std::string lyricsFrom(const Score& score, int staff, int voice, Moment at, int verse)
{
    std::string out;
    for (const Moment& note : sungNotes(score, staff, voice, at, SIZE_MAX)) {
        const std::string lyric = eventAt(score, staff, voice, note)->lyricOf(verse);
        if (lyric.empty())
            break;
        if (!out.empty() && out.back() != '-')
            out += ' ';
        out += lyric;
    }
    return out;
}

LyricsWritten withLyrics(const Score& score, int staff, int voice, Moment at, const std::vector<std::string>& syllables,
                         int verse)
{
    const size_t old = syllablesOf(lyricsFrom(score, staff, voice, at, verse)).size();
    const std::vector<Moment> notes = sungNotes(score, staff, voice, at, std::max(old, syllables.size()));
    LyricsWritten out{score, std::max(0, int(syllables.size()) - int(notes.size()))};
    if (notes.empty())
        return out;
    size_t next = 0;
    out.score = mapNotes(score, {staff, notes.front(), advance(score, notes.back(), {1, 192}), 0, voice},
                         [&](Event& event, int, Moment m) {
                             if (next < notes.size() && m == notes[next]) {
                                 const std::string syllable = next < syllables.size() ? syllables[next] : "";
                                 if (event.lyricOf(verse) != syllable && event.verseCount() < 2)
                                     event.lyricLift = 0;
                                 event.setLyric(verse, syllable);
                                 ++next;
                             }
                         });
    return out;
}

std::string fingeringsFrom(const Score& score, int staff, int voice, Moment at)
{
    std::string out;
    std::string skipped;
    for (const Moment& note : sungNotes(score, staff, voice, at, SIZE_MAX)) {
        const std::string& fingering = eventAt(score, staff, voice, note)->fingering;
        // One without a fingering does not end the row, but two do.
        if (fingering.empty() && (out.empty() || !skipped.empty()))
            break;
        if (fingering.empty()) {
            skipped = " _";
            continue;
        }
        out += std::exchange(skipped, {}) + (out.empty() ? "" : " ") + fingering;
    }
    return out;
}

std::optional<LyricsWritten> withFingerings(const Score& score, int staff, int voice, Moment at, const std::string& text)
{
    std::vector<std::string> words;
    std::stringstream in(text);
    for (std::string word; in >> word;) {
        bool letter = true; // whether a finger has to come next
        for (char c : word) {
            if (letter ? std::string("012345pimaT").find(c) == std::string::npos : c != '+')
                if (word != "_")
                    return std::nullopt;
            letter = !letter;
        }
        if (letter || word.size() > 9)
            return std::nullopt;
        words.push_back(word == "_" ? "" : word);
    }
    std::stringstream before(fingeringsFrom(score, staff, voice, at));
    size_t old = 0;
    for (std::string word; before >> word;)
        ++old;
    const std::vector<Moment> notes = sungNotes(score, staff, voice, at, std::max(old, words.size()));
    LyricsWritten out{score, std::max(0, int(words.size()) - int(notes.size()))};
    if (notes.empty())
        return out;
    size_t next = 0;
    out.score = mapNotes(score, {staff, notes.front(), advance(score, notes.back(), {1, 192}), 0, voice}, [&](Event& event, int, Moment m) {
        if (next < notes.size() && m == notes[next]) {
            const std::string fingering = next < words.size() ? words[next] : "";
            if (event.fingering != fingering)
                event.fingeringLift = 0;
            event.fingering = fingering;
            ++next;
        }
    });
    return out;
}

std::optional<std::vector<Grace>> gracesFromText(const Score& score, int staff, int voice, Moment at, const std::string& text)
{
    const Event* event = eventAt(score, staff, voice, at);
    if (!event || event->isRest())
        return std::nullopt;
    std::vector<std::vector<std::string>> words;
    std::stringstream in(text);
    for (std::string word; in >> word;) {
        words.emplace_back();
        std::stringstream chord(word);
        for (std::string name; std::getline(chord, name, '+');)
            words.back().push_back(name);
    }
    std::vector<Grace> out(words.size());
    int near = score.written(staff, at.bar, event->notes.back().pitch()).diatonic();
    for (size_t i = words.size(); i-- > 0;) {
        out[i].slash = words.size() == 1;
        out[i].value = words.size() == 1 ? NoteValue::Eighth : NoteValue::Sixteenth;
        for (const std::string& name : words[i]) {
            const size_t step = name.empty() ? std::string::npos : std::string("cdefgabCDEFGAB").find(name[0]);
            if (step == std::string::npos)
                return std::nullopt;
            size_t n = 1;
            std::optional<int> alter;
            for (; n < name.size() && (name[n] == '#' || name[n] == 'b' || name[n] == 'n'); ++n)
                alter = name[n] == 'n' ? 0 : alter.value_or(0) + (name[n] == '#' ? 1 : -1);
            int position = Pitch::nearest(near, int(step % 7));
            if (n + 1 == name.size() && name[n] >= '0' && name[n] <= '9')
                position = 7 * (name[n++] - '0') + int(step % 7);
            if (n != name.size() || std::abs(alter.value_or(0)) > 2)
                return std::nullopt;
            const Pitch pitch = score.sounding(staff, at.bar, Pitch::fromDiatonic(position, alter.value_or(alterInForce(score, staff, at, position))));
            if (pitch.midi() < 0 || pitch.midi() > 127)
                return std::nullopt;
            if (std::ranges::none_of(out[i].notes, [&](const Note& other) { return other.pitch() == pitch; }))
                out[i].notes.push_back({0, pitch});
            near = position;
        }
        if (out[i].notes.empty())
            return std::nullopt;
    }
    return out;
}

std::string gracesAt(const Score& score, int staff, int voice, Moment at)
{
    std::string out;
    if (const Event* event = eventAt(score, staff, voice, at)) {
        for (const Grace& grace : event->graces) {
            out += out.empty() ? "" : " ";
            for (size_t i = 0; i < grace.notes.size(); ++i) {
                const Pitch written = score.written(staff, at.bar, grace.notes[i].pitch());
                std::string name = written.name();
                if (written.alter == 0 && alterInForce(score, staff, at, written.diatonic()) != 0)
                    name.insert(1, "n");
                out += (i ? "+" : "") + name;
            }
        }
    }
    return out;
}

Score withGraces(const Score& score, int staff, int voice, Moment at, std::vector<Grace> graces)
{
    Id next = score.nextId;
    for (Grace& grace : graces) {
        std::ranges::sort(grace.notes, {}, [](const Note& n) { return std::pair(n.pitch().diatonic(), n.pitch().alter); });
        for (Note& note : grace.notes)
            note.id = next++;
    }
    Score out = mapNotes(score, {staff, at, advance(score, at, {1, 192}), 0, voice}, [&](Event& event, int, Moment) { event.graces = graces; });
    out.nextId = next;
    return out;
}

std::optional<std::string> chordFromText(const std::string& text)
{
    std::string out = text;
    if (out == "N.C." || out == "n.c." || out == "NC" || out == "nc")
        return "N.C.";
    const auto capital = [&](size_t at) {
        if (at < out.size() && out[at] >= 'a' && out[at] <= 'g')
            out[at] = char(out[at] - 'a' + 'A');
    };
    capital(0);
    if (noteNameLength(out) == 0 || out.size() > 24)
        return std::nullopt;
    if (const size_t slash = out.rfind('/'); slash != std::string::npos)
        capital(slash + 1);
    return out;
}

std::string transposeChord(const std::string& chord, int steps, int semitones)
{
    const auto moved = [&](const std::string& text) {
        const size_t length = noteNameLength(text);
        if (length == 0)
            return text;
        const Pitch root = *Pitch::fromName(text.substr(0, length) + "4");
        const std::string name = transposeBy(root, steps, semitones).name();
        return name.substr(0, name.find_first_of("0123456789")) + text.substr(length);
    };
    const size_t slash = chord.rfind('/');
    if (slash == std::string::npos)
        return moved(chord);
    return moved(chord.substr(0, slash)) + "/" + moved(chord.substr(slash + 1));
}

Moment nextBeat(const Score& score, Moment at)
{
    const std::vector<Fraction> beats = score.barInfo[at.bar].beatStarts();
    const auto next = std::ranges::upper_bound(beats, at.offset);
    return next != beats.end() ? Moment{at.bar, *next} : Moment{at.bar + 1, 0};
}

std::string writtenChord(const Score& score, int staff, int bar, const std::string& chord)
{
    const Pitch middleC;
    const Pitch written = score.written(staff, bar, middleC);
    return transposeChord(chord, written.diatonic() - middleC.diatonic(), written.midi() - middleC.midi());
}

std::string soundingChord(const Score& score, int staff, int bar, const std::string& chord)
{
    const Pitch middleC;
    const Pitch written = score.written(staff, bar, middleC);
    return transposeChord(chord, middleC.diatonic() - written.diatonic(), middleC.midi() - written.midi());
}

std::string chordAt(const Score& score, int staff, Moment at)
{
    if (at.bar < score.barCount()) {
        for (const Mark& mark : score.bar(staff, at.bar).marks) {
            if (mark.kind == Mark::Chord && mark.at == at.offset)
                return mark.text;
        }
    }
    return {};
}

std::optional<Score> withChords(const Score& score, int staff, Moment at, const std::string& text)
{
    Score out = score;
    const auto isChord = [](const Mark& m) { return m.kind == Mark::Chord; };
    std::string spaced;
    for (char c : text)
        spaced += c == '|' ? " | " : std::string(1, c);
    std::stringstream words(spaced);
    bool any = false;
    for (std::string word; words >> word; any = true) {
        if (at.bar >= out.barCount())
            break; // the rest falls after the last bar
        if (word == "|") {
            at = {at.bar + 1, 0};
            continue;
        }
        if (word == "~") {
            out = mapMarks(out, staff, at.bar, [&](std::vector<Mark>& marks) { removeMarks(marks, at.offset, isChord); });
        } else if (word != ".") {
            const auto chord = chordFromText(word);
            if (!chord)
                return std::nullopt;
            out = mapMarks(out, staff, at.bar, [&](std::vector<Mark>& marks) {
                removeMarks(marks, at.offset, isChord);
                marks.push_back({Mark::Chord, at.offset, *chord});
            });
        }
        const int bar = at.bar;
        at = nextBeat(out, at);
        // After the last beat, a barline that is typed is the one that was just crossed.
        if (at.bar > bar && words >> std::ws && words.peek() == '|')
            words.get();
    }
    if (!any && at.bar < out.barCount())
        out = mapMarks(out, staff, at.bar, [&](std::vector<Mark>& marks) { removeMarks(marks, at.offset, isChord); });
    return out;
}

const std::vector<std::string>& dynamicLevels()
{
    static const std::vector<std::string> levels = {"ppp", "pp", "p", "mp", "mf", "f", "ff", "fff"};
    return levels;
}

Score withDynamic(const Score& score, int staff, Moment at, const std::string& text)
{
    return mapMarks(score, staff, at.bar, [&](std::vector<Mark>& marks) {
        const bool there = std::ranges::any_of(
            marks, [&](const Mark& m) { return m.kind == Mark::Dynamic && m.at == at.offset && m.text == text; });
        removeMarks(marks, at.offset, [](const Mark& m) { return m.kind == Mark::Dynamic; });
        if (!there && !text.empty())
            marks.push_back({Mark::Dynamic, at.offset, text});
    });
}

Score withHairpin(const Score& score, int staff, Moment start, Moment end, Mark::Kind kind)
{
    const Mark mark{kind, start.offset, "", distance(score, start, end)};
    return mapMarks(score, staff, start.bar, [&](std::vector<Mark>& marks) {
        const bool there = std::ranges::any_of(marks, [&](const Mark& m) { return m.kind == kind && m.at == mark.at && m.length == mark.length; });
        removeMarks(marks, start.offset, [](const Mark& m) { return m.isHairpin(); });
        if (!there)
            marks.push_back(mark);
    });
}

Score withLine(const Score& score, int staff, Moment start, Moment end, Mark::Kind kind, const std::string& text)
{
    const Mark mark{kind, start.offset, text, distance(score, start, end)};
    Score out = score;
    bool there = false;
    for (int bar = 0; bar <= std::min(end.bar, score.barCount() - 1); ++bar) {
        const auto overlaps = [&](const Mark& m) {
            const Moment at{bar, m.at};
            return m.kind == kind && at < end && advance(score, at, m.length) > start;
        };
        if (std::ranges::none_of(score.bar(staff, bar).marks, overlaps))
            continue;
        out = mapMarks(out, staff, bar, [&](std::vector<Mark>& marks) {
            there = there || (bar == start.bar && std::ranges::any_of(marks, [&](const Mark& m) {
                return m.kind == kind && m.at == mark.at && m.length == mark.length && m.text == text;
            }));
            std::erase_if(marks, overlaps);
        });
    }
    return there ? out : mapMarks(out, staff, start.bar, [&](std::vector<Mark>& marks) { marks.push_back(mark); });
}

std::string textAt(const Score& score, int staff, Moment at)
{
    if (at.bar < score.barCount()) {
        for (const Mark& mark : score.bar(staff, at.bar).marks) {
            if (mark.kind == Mark::Text && mark.at == at.offset)
                return mark.text;
        }
    }
    return {};
}

Score withText(const Score& score, int staff, Moment at, const std::string& text)
{
    return mapMarks(score, staff, at.bar, [&](std::vector<Mark>& marks) {
        const auto old = std::ranges::find_if(marks, [&](const Mark& m) { return m.kind == Mark::Text && m.at == at.offset; });
        if (old != marks.end() && !text.empty())
            old->text = text;
        else if (old != marks.end())
            marks.erase(old);
        else if (!text.empty())
            marks.push_back({Mark::Text, at.offset, text});
    });
}

KeyChange transposeToKey(const Score& score, const Range& range, int fifths)
{
    const int change = fifths - score.barInfo[range.start.bar].fifths;
    int semitones = ((7 * change) % 12 + 12) % 12;
    if (semitones > 6)
        semitones -= 12;
    const int steps = (7 * semitones - change) / 12;
    // Stay within seven sharps or flats.
    const auto wrap = [&](int f) { return f > 7 ? 1 : f < -7 ? -1 : 0; };
    KeyChange out;
    out.score = mapPitches(score, range, [&](const Pitch& p, const BarInfo& info) {
        return transposeBy(p, steps + wrap(info.fifths + change), semitones);
    });
    const int endBar = range.end.bar + (range.end.offset > Fraction(0) ? 1 : 0);
    if (range.voice)
        return out;
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int bar = range.start.bar; bar < endBar; ++bar) {
            if (score.bar(staff, bar).marks.empty())
                continue;
            out.score = mapMarks(out.score, staff, bar, [&](std::vector<Mark>& marks) {
                for (Mark& m : marks) {
                    if (m.kind == Mark::Chord && Moment{bar, m.at} >= range.start && Moment{bar, m.at} < range.end)
                        m.text = transposeChord(m.text, steps + wrap(score.barInfo[bar].fifths + change), semitones);
                }
            });
        }
    }
    out.keyChanged = range.start.offset == Fraction(0) && range.end.offset == Fraction(0) && range.staff == 0
        && range.lastStaff() == score.staffCount() - 1;
    for (int bar = range.start.bar; out.keyChanged && bar < range.end.bar; ++bar) {
        int& f = out.score.barInfo[bar].fifths;
        f += change - 12 * wrap(f + change);
    }
    return out;
}

std::pair<int, int> stavesOfPart(const Score& score, int staff)
{
    const Id part = score.staves[staff]->part;
    int first = staff;
    int last = staff;
    while (first > 0 && score.staves[first - 1]->part == part)
        --first;
    while (last + 1 < score.staffCount() && score.staves[last + 1]->part == part)
        ++last;
    return {first, last};
}

Score partOf(const Score& score, Id part)
{
    Score out = score;
    std::erase_if(out.staves, [&](const StaffPtr& s) { return s->part != part; });
    out.concertPitch = false;
    return out;
}

Score withInstrument(const Score& score, int staff, const Instrument& instrument)
{
    Score added = makeScore({instrument}, score.barCount());
    Score out = score;
    std::vector<StaffPtr> staves;
    const Id part = out.nextId++;
    for (const StaffPtr& s : added.staves) {
        auto copy = std::make_shared<Staff>(*s);
        copy->id = out.nextId++;
        copy->part = part;
        staves.push_back(std::move(copy));
    }
    out.staves.insert(out.staves.begin() + stavesOfPart(score, staff).second + 1, staves.begin(), staves.end());
    renumber(out);
    return out;
}

Score withoutInstrument(const Score& score, int staff)
{
    const auto [first, last] = stavesOfPart(score, staff);
    Score out = score;
    out.staves.erase(out.staves.begin() + first, out.staves.begin() + last + 1);
    renumber(out);
    return out;
}

Score withInstrumentMoved(const Score& score, int staff, int by)
{
    Score out = score;
    const auto [first, last] = stavesOfPart(score, staff);
    const auto at = out.staves.begin();
    if (by < 0 && first > 0)
        std::rotate(at + stavesOfPart(score, first - 1).first, at + first, at + last + 1);
    else if (by > 0 && last + 1 < score.staffCount())
        std::rotate(at + first, at + last + 1, at + stavesOfPart(score, last + 1).second + 1);
    renumber(out);
    return out;
}

} // namespace toccata
