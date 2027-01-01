#include "model/marks.h"

#include "model/edit.h"

#include <algorithm>
#include <cmath>

namespace toccata {
namespace {

constexpr std::pair<Articulation, const char*> signNames[] = {
    {Staccato, "Staccato"}, {Tenuto, "Tenuto"}, {Accent, "Accent"}, {Marcato, "Marcato"}, {Fermata, "Fermata"}, {Trill, "Trill"},
    {Turn, "Turn"}, {InvertedTurn, "Inverted turn"}, {Mordent, "Mordent"}, {ShortTrill, "Short trill"},
    {Tremolo1, "Tremolo with 1 stroke"}, {Tremolo2, "Tremolo with 2 strokes"}, {Tremolo3, "Tremolo with 3 strokes"},
    {Arpeggio, "Arpeggio"}, {ArpeggioUp, "Arpeggio up"}, {ArpeggioDown, "Arpeggio down"}, {Glissando, "Glissando"},
    {BreathMark, "Breath mark"}, {Caesura, "Caesura"}, {DownBow, "Down bow"}, {UpBow, "Up bow"}, {Harmonic, "Harmonic"},
    {Stopped, "Stopped"}, {SnapPizzicato, "Snap pizzicato"}};

MarkRef::Kind kindOf(const Mark& mark)
{
    switch (mark.kind) {
    case Mark::Chord: return MarkRef::Chord;
    case Mark::Crescendo:
    case Mark::Diminuendo: return MarkRef::Hairpin;
    case Mark::Ottava: return MarkRef::Ottava;
    case Mark::Pedal: return MarkRef::Pedal;
    case Mark::Text: return MarkRef::Text;
    case Mark::Dynamic: break;
    }
    return MarkRef::Dynamic;
}

bool isMark(const MarkRef& ref, const Mark& mark)
{
    return kindOf(mark) == ref.kind && mark.at == ref.at.offset;
}

const Mark* findMark(const Score& score, const MarkRef& ref)
{
    if (ref.staff < 0 || ref.staff >= score.staffCount() || ref.at.bar < 0 || ref.at.bar >= score.barCount())
        return nullptr;
    const std::vector<Mark>& marks = score.bar(ref.staff, ref.at.bar).marks;
    const auto found = std::ranges::find_if(marks, [&](const Mark& m) { return isMark(ref, m); });
    return found == marks.end() ? nullptr : &*found;
}

bool onNote(const MarkRef& ref) { return ref.kind == MarkRef::Lyric || ref.kind == MarkRef::Sign || ref.kind == MarkRef::Fingering; }

// The note that starts exactly at a moment.
const Event* noteAt(const Score& score, int staff, int voice, Moment at)
{
    if (staff < 0 || staff >= score.staffCount() || voice < 0 || voice >= maxVoices || at.bar < 0 || at.bar >= score.barCount())
        return nullptr;
    Fraction start;
    const Event* event = eventAt(score, staff, voice, at, &start);
    return event && !event->isRest() && start == at.offset ? event : nullptr;
}

Score mapNote(const Score& score, const MarkRef& ref, Moment at, const std::function<void(Event&)>& change)
{
    return mapNotes(score, {ref.staff, at, advance(score, at, {1, 192}), 0, ref.voice}, [&](Event& event, int, Moment m) {
        if (m == at)
            change(event);
    });
}

Score removeAt(const Score& score, const MarkRef& ref)
{
    return mapMarks(score, ref.staff, ref.at.bar, [&](std::vector<Mark>& marks) {
        std::erase_if(marks, [&](const Mark& m) { return isMark(ref, m); });
    });
}

Score putAt(const Score& score, int staff, Moment at, Mark mark)
{
    mark.at = at.offset;
    if (mark.hasLength())
        mark.length = std::min(mark.length, distance(score, at, {score.barCount(), 0}));
    return mapMarks(score, staff, at.bar, [&](std::vector<Mark>& marks) { marks.push_back(std::move(mark)); });
}

} // namespace

std::vector<MarkRef> marksIn(const Score& score, const Range& range)
{
    std::vector<MarkRef> out;
    const int last = std::min(range.end.bar, score.barCount() - 1);
    for (int bar = range.start.bar; bar <= last; ++bar) {
        if (Moment{bar, 0} < range.start)
            continue;
        if (Moment{bar, 0} >= range.end)
            break;
        if (score.barInfo[bar].rehearsal)
            out.push_back({MarkRef::Rehearsal, 0, 0, {bar, 0}});
        if (score.barInfo[bar].tempo > 0)
            out.push_back({MarkRef::Tempo, 0, 0, {bar, 0}});
        if (!score.barInfo[bar].text.empty())
            out.push_back({MarkRef::BarText, 0, 0, {bar, 0}});
    }
    for (int staff = range.staff; staff <= range.lastStaff(); ++staff) {
        for (int bar = range.start.bar; bar <= last; ++bar) {
            const Bar& music = score.bar(staff, bar);
            const auto inside = [&](Fraction at) { return Moment{bar, at} >= range.start && Moment{bar, at} < range.end; };
            for (const Mark& mark : music.marks) {
                if (inside(mark.at))
                    out.push_back({kindOf(mark), staff, 0, {bar, mark.at}});
            }
            for (int voice = 0; voice < int(music.voices.size()); ++voice) {
                Fraction at;
                for (const Event& event : music.voices[size_t(voice)].events) {
                    if (inside(at) && !(range.voice && *range.voice != voice)) {
                        for (const auto& [sign, name] : signNames) {
                            if (event.articulations & sign)
                                out.push_back({MarkRef::Sign, staff, voice, {bar, at}, sign});
                        }
                        if (!event.fingering.empty())
                            out.push_back({MarkRef::Fingering, staff, voice, {bar, at}});
                        for (int verse = 0; verse < event.verseCount(); ++verse) {
                            if (const std::string text = event.lyricOf(verse); !text.empty() && text != "_")
                                out.push_back({MarkRef::Lyric, staff, voice, {bar, at}, unsigned(verse)});
                        }
                    }
                    at += event.length();
                }
            }
        }
    }
    std::ranges::stable_sort(out, {}, &MarkRef::at);
    return out;
}

bool markExists(const Score& score, const MarkRef& ref)
{
    if (ref.forEverybody()) {
        if (ref.at.bar < 0 || ref.at.bar >= score.barCount() || ref.at.offset != Fraction(0) || ref.staff != 0)
            return false;
        const BarInfo& info = score.barInfo[ref.at.bar];
        return ref.kind == MarkRef::Tempo ? info.tempo > 0 : ref.kind == MarkRef::BarText ? !info.text.empty() : info.rehearsal;
    }
    if (!onNote(ref))
        return findMark(score, ref) != nullptr;
    const Event* event = noteAt(score, ref.staff, ref.voice, ref.at);
    if (!event)
        return false;
    if (ref.kind == MarkRef::Fingering)
        return !event->fingering.empty();
    if (ref.kind == MarkRef::Sign)
        return (event->articulations & ref.sign) != 0;
    const std::string text = event->lyricOf(int(ref.sign));
    return !text.empty() && text != "_";
}

std::string nameOfSign(unsigned sign)
{
    const auto found = std::ranges::find(signNames, sign, [](const auto& s) { return unsigned(s.first); });
    return found == std::end(signNames) ? std::string() : found->second;
}

std::string describeMark(const Score& score, const MarkRef& ref)
{
    if (!markExists(score, ref))
        return {};
    switch (ref.kind) {
    case MarkRef::Dynamic: return "Dynamic " + findMark(score, ref)->text;
    case MarkRef::Hairpin: return findMark(score, ref)->kind == Mark::Crescendo ? "Crescendo" : "Diminuendo";
    case MarkRef::Chord: return "Chord symbol " + findMark(score, ref)->text;
    case MarkRef::Lyric: return "Lyric " + noteAt(score, ref.staff, ref.voice, ref.at)->lyricOf(int(ref.sign)) + (ref.sign ? " in verse " + std::to_string(ref.sign + 1) : "");
    case MarkRef::Sign: {
        const Event* event = noteAt(score, ref.staff, ref.voice, ref.at);
        std::string out = nameOfSign(ref.sign);
        const auto add = [&](const std::optional<int>& alter, const char* where) {
            if (alter && ref.sign & ornaments)
                out += std::string(" with a ") + (*alter > 0 ? "sharp " : *alter < 0 ? "flat " : "natural ") + where;
        };
        add(event->ornamentAbove, "above");
        add(event->ornamentBelow, "below");
        return out;
    }
    case MarkRef::Ottava: return findMark(score, ref)->text + " line";
    case MarkRef::Pedal: return "Pedal";
    case MarkRef::Text: return "Text " + findMark(score, ref)->text;
    case MarkRef::BarText: return "Text for everybody " + score.barInfo[ref.at.bar].text;
    case MarkRef::Fingering: return "Fingering " + noteAt(score, ref.staff, ref.voice, ref.at)->fingering;
    case MarkRef::Tempo: {
        const BarInfo& info = score.barInfo[ref.at.bar];
        return "Tempo " + (info.tempoText.empty() ? "" : info.tempoText + " ") + std::to_string(std::lround(info.tempo));
    }
    case MarkRef::Rehearsal: return "Rehearsal mark " + score.rehearsalMark(ref.at.bar);
    }
    return {};
}

int liftOf(const Score& score, const MarkRef& ref)
{
    if (!markExists(score, ref))
        return 0;
    switch (ref.kind) {
    case MarkRef::Tempo: return score.barInfo[ref.at.bar].tempoLift;
    case MarkRef::Rehearsal: return score.barInfo[ref.at.bar].rehearsalLift;
    case MarkRef::BarText: return score.barInfo[ref.at.bar].textLift;
    case MarkRef::Fingering: return noteAt(score, ref.staff, ref.voice, ref.at)->fingeringLift;
    case MarkRef::Lyric: return noteAt(score, ref.staff, ref.voice, ref.at)->lyricLift;
    case MarkRef::Sign: return noteAt(score, ref.staff, ref.voice, ref.at)->liftOf(ref.sign);
    default: return findMark(score, ref)->lift;
    }
}

Score withLift(const Score& score, const MarkRef& ref, int lift)
{
    if (!markExists(score, ref) || !ref.hasHeight())
        return score;
    lift = std::clamp(lift, -mostLift, mostLift);
    Score out = score;
    switch (ref.kind) {
    case MarkRef::Tempo: out.barInfo[ref.at.bar].tempoLift = lift; return out;
    case MarkRef::Rehearsal: out.barInfo[ref.at.bar].rehearsalLift = lift; return out;
    case MarkRef::BarText: out.barInfo[ref.at.bar].textLift = lift; return out;
    case MarkRef::Fingering: return mapNote(score, ref, ref.at, [&](Event& event) { event.fingeringLift = lift; });
    case MarkRef::Lyric: return mapNote(score, ref, ref.at, [&](Event& event) { event.lyricLift = lift; });
    case MarkRef::Sign: return mapNote(score, ref, ref.at, [&](Event& event) { event.setLift(ref.sign, lift); });
    default:
        return mapMarks(score, ref.staff, ref.at.bar, [&](std::vector<Mark>& marks) {
            std::ranges::find_if(marks, [&](const Mark& m) { return isMark(ref, m); })->lift = lift;
        });
    }
}

std::string describeLift(int lift)
{
    if (lift == 0)
        return "at its standard height";
    const int steps = std::abs(lift);
    const std::string number = steps == 1 ? "half a space" : std::to_string(steps / 2) + (steps % 2 ? ".5" : "") + (steps == 2 ? " space" : " spaces");
    return number + (lift > 0 ? " above" : " below") + " its standard height";
}

bool canMoveMark(const Score& score, const MarkRef& ref, Moment to)
{
    if (!markExists(score, ref) || to.bar < 0 || to.bar >= score.barCount() || to.offset < Fraction(0)
        || to.offset >= score.barInfo[to.bar].length())
        return false;
    if (to == ref.at)
        return true;
    if (ref.forEverybody()) {
        const BarInfo& there = score.barInfo[to.bar];
        if (ref.kind == MarkRef::BarText)
            return to.offset == Fraction(0);
        // Bar 1 always has a tempo, and all rehearsal marks are the same but for their letter.
        return to.offset == Fraction(0) && (ref.kind == MarkRef::Tempo ? ref.at.bar > 0 || there.tempo > 0 : !there.rehearsal);
    }
    if (!onNote(ref))
        return true;
    const Event* event = noteAt(score, ref.staff, ref.voice, to);
    if (!event)
        return false;
    if (ref.kind == MarkRef::Sign)
        return !(event->articulations & ref.sign);
    if (ref.kind == MarkRef::Fingering)
        return true;
    // The later notes of a tie are not sung.
    const auto before = previousMoment(score, ref.staff, ref.voice, to);
    const Event* last = before ? eventAt(score, ref.staff, ref.voice, *before) : nullptr;
    return !last || std::ranges::none_of(last->notes, &Note::tiedToNext);
}

std::optional<Moment> nextPlace(const Score& score, const MarkRef& ref, int voice, bool forward)
{
    Moment at = ref.at;
    while (true) {
        std::optional<Moment> next;
        if (ref.forEverybody()) {
            next = Moment{at.bar + (forward ? 1 : -1), 0};
            if (next->bar < 0 || next->bar >= score.barCount())
                return std::nullopt;
        } else {
            next = forward ? nextMoment(score, ref.staff, voice, at) : previousMoment(score, ref.staff, voice, at);
        }
        if (!next || *next == at)
            return std::nullopt;
        if (canMoveMark(score, ref, *next))
            return next;
        at = *next;
    }
}

Score withMarkMoved(const Score& score, const MarkRef& ref, Moment to)
{
    if (to == ref.at || !canMoveMark(score, ref, to))
        return score;
    Score out = score;
    if (ref.forEverybody()) {
        BarInfo& a = out.barInfo[ref.at.bar];
        BarInfo& b = out.barInfo[to.bar];
        if (ref.kind == MarkRef::Rehearsal) {
            std::swap(a.rehearsal, b.rehearsal);
            std::swap(a.rehearsalLift, b.rehearsalLift);
        } else if (ref.kind == MarkRef::BarText) {
            std::swap(a.text, b.text);
            std::swap(a.textLift, b.textLift);
        } else {
            std::swap(a.tempo, b.tempo);
            std::swap(a.tempoText, b.tempoText);
            std::swap(a.tempoLift, b.tempoLift);
        }
        return out;
    }
    if (onNote(ref)) {
        const Event from = *noteAt(score, ref.staff, ref.voice, ref.at);
        const Event there = *noteAt(score, ref.staff, ref.voice, to);
        const auto give = [&](Event& event, const Event& other, unsigned taken, unsigned given) {
            if (ref.kind == MarkRef::Lyric) {
                event.setLyric(int(ref.sign), other.lyricOf(int(ref.sign)));
                if (event.verseCount() > 0 && other.verseCount() > 0)
                    event.lyricLift = other.lyricLift;
                return;
            }
            if (ref.kind == MarkRef::Fingering) {
                event.fingering = other.fingering;
                event.fingeringLift = other.fingeringLift;
                return;
            }
            if (ref.sign & ornaments) {
                event.ornamentAbove = other.ornamentAbove;
                event.ornamentBelow = other.ornamentBelow;
            }
            event.setLift(taken, 0);
            event.articulations = (event.articulations & ~taken) | given;
            if (given)
                event.setLift(given, other.liftOf(given));
        };
        // A note has one ornament at most, and one tremolo, and so on.
        const unsigned back = ref.kind == MarkRef::Sign ? there.articulations & groupOf(ref.sign) : 0;
        out = mapNote(out, ref, ref.at, [&](Event& event) { give(event, there, ref.sign, back); });
        return mapNote(out, ref, to, [&](Event& event) { give(event, from, back, ref.sign); });
    }
    const Mark mark = *findMark(score, ref);
    MarkRef other = ref;
    other.at = to;
    const Mark* there = findMark(score, other);
    const std::optional<Mark> back = there ? std::optional(*there) : std::nullopt;
    out = removeAt(removeAt(out, ref), other);
    out = putAt(out, ref.staff, to, mark);
    return back ? putAt(out, ref.staff, ref.at, *back) : out;
}

Score withoutMark(const Score& score, const MarkRef& ref)
{
    if (!markExists(score, ref) || (ref.kind == MarkRef::Tempo && ref.at.bar == 0)) // bar 1 always has a tempo
        return score;
    Score out = score;
    switch (ref.kind) {
    case MarkRef::Tempo: {
        BarInfo& info = out.barInfo[ref.at.bar];
        info.tempo = 0;
        info.tempoText.clear();
        info.tempoLift = 0;
        return out;
    }
    case MarkRef::Rehearsal:
        out.barInfo[ref.at.bar].rehearsal = false;
        out.barInfo[ref.at.bar].rehearsalLift = 0;
        return out;
    case MarkRef::BarText:
        out.barInfo[ref.at.bar].text.clear();
        out.barInfo[ref.at.bar].textLift = 0;
        return out;
    case MarkRef::Fingering:
        return mapNote(score, ref, ref.at, [&](Event& event) {
            event.fingering.clear();
            event.fingeringLift = 0;
        });
    case MarkRef::Lyric: return mapNote(score, ref, ref.at, [&](Event& event) { event.setLyric(int(ref.sign), ""); });
    case MarkRef::Sign:
        return mapNote(score, ref, ref.at, [&](Event& event) {
            event.setLift(ref.sign, 0);
            event.articulations &= ~ref.sign;
            if (ref.sign & ornaments) {
                event.ornamentAbove.reset();
                event.ornamentBelow.reset();
            }
        });
    default: return removeAt(score, ref);
    }
}

} // namespace toccata
