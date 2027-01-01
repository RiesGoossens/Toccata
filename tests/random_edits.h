#pragma once
#include "model/edit.h"
#include "model/instruments.h"
#include "model/marks.h"
#include "model/notation.h"

#include <array>
#include <random>

namespace toccata {

// Applies random edits of every kind to a small score, the same ones for the same seed.
class RandomEdits {
public:
    explicit RandomEdits(unsigned seed) : m_random(seed) {}

    Score score = makeScore({violin(), *instrumentById("piano")}, 4);

    int pick(int n) { return int(m_random() % unsigned(n)); }

    void step()
    {
        const int staff = pick(3);
        const int voice = pick(3) ? 0 : pick(maxVoices);
        const std::optional<int> only = pick(2) ? std::optional(voice) : std::nullopt;
        const Moment at = place();
        const Fraction length = lengths();
        const Moment end = advance(score, at, length);
        switch (pick(39)) {
        case 0: {
            const Range range = wholeTriplets(score, {staff, at, end, pick(3 - staff), only});
            const int to = pick(3);
            const std::optional<int> toVoice = only && pick(2) ? std::optional(pick(maxVoices)) : std::nullopt;
            const Moment start = pastePlace(score, to, std::min(range.moreStaves, 2 - to), toVoice ? toVoice : only, place());
            score = copyRange(score, range, to, start, toVoice);
            break;
        }
        case 1: score = clearRange(score, {staff, at, end, pick(3 - staff), only}); break;
        case 2:
            if (score.barCount() < 30)
                score = insertBars(score, pick(score.barCount() + 1), 1 + pick(2));
            else
                score = removeBars(score, pick(10), 10 + pick(12));
            break;
        case 3: {
            const int first = pick(score.barCount());
            score = removeBars(score, first, std::min(score.barCount(), first + 1 + pick(2)));
            break;
        }
        case 4: {
            static constexpr std::pair<int, int> times[] = {{4, 4}, {3, 4}, {6, 8}, {2, 2}, {5, 8}, {7, 8}, {3, 16}, {5, 4}, {12, 8}};
            const auto [beats, unit] = times[pick(9)];
            const int first = pick(score.barCount());
            score = withTime(score, first, first + 1 + pick(score.barCount() - first), beats, unit);
            break;
        }
        case 5: score = withKey(score, at.bar, at.bar + 1 + pick(score.barCount() - at.bar), pick(15) - 7); break;
        case 6:
            if (auto tied = toggleTie(score, staff, voice, at))
                score = std::move(*tied);
            break;
        case 7: {
            const int steps = pick(9) - 4;
            score = mapPitches(score, {staff, at, end}, [&](const Pitch& p, const BarInfo& bar) {
                return p.octave > 2 && p.octave < 8 ? transposeDiatonic(p, steps, bar.fifths) : Pitch{0, 0, 5};
            });
            break;
        }
        case 8:
            if (auto changed = toggleTriplet(score, staff, voice, startAt(staff, voice, at), pick(3) ? 3 : 5))
                score = std::move(*changed);
            break;
        case 9: score = withLength(score, staff, voice, startAt(staff, voice, at), duration()); break;
        case 10: {
            // A slur over what is in the range, if it is long enough.
            const Range range{staff, at, end, 0, voice};
            std::vector<Moment> starts;
            mapNotes(score, range, [&](Event&, int, Moment m) { starts.push_back(m); });
            if (starts.size() > 1) {
                score = withoutBrokenTies(mapNotes(score, range, [&](Event& e, int, Moment m) {
                    e.slurStart = m == starts.front() || (m == starts.back() && e.slurStart);
                    e.slurEnd = m == starts.back() || (m == starts.front() && e.slurEnd);
                }));
            }
            break;
        }
        case 11: {
            const unsigned articulations = unsigned(pick(32)) | (pick(3) ? 0u : 32u << pick(5));
            score = mapNotes(score, {staff, at, end, 0, only}, [&](Event& e, int, Moment) { e.articulations = articulations; });
            break;
        }
        case 12: score = withLyrics(score, staff, voice, at, {"Glo-", "ri-", "a", "_"}).score; break;
        case 13:
            if (auto chords = withChords(score, staff, at, pick(3) ? "Am7 . Bb/D | F#dim" : ""))
                score = std::move(*chords);
            break;
        case 14: score = withDynamic(score, staff, at, pick(4) ? dynamicLevels()[size_t(pick(8))] : ""); break;
        case 15: score = withHairpin(score, staff, at, end, pick(2) ? Mark::Crescendo : Mark::Diminuendo); break;
        case 16: {
            BarInfo& info = score.barInfo[size_t(at.bar)];
            info.rehearsal = !info.rehearsal;
            info.tempo = at.bar == 0 || pick(2) ? 40 + pick(100) : 0;
            info.tempoText = info.tempo > 0 && pick(2) ? "Allegro" : "";
            break;
        }
        case 17:
            if (auto written = writeNote(score, staff, voice, at, {NoteValue(pick(6)), 0}, pick(2) ? 3 : 5, {{{pick(7), 0, 5}}}))
                score = std::move(written->score);
            break;
        case 18: {
            const Moment start = startAt(staff, voice, at);
            if (const auto graces = gracesFromText(score, staff, voice, start, pick(4) ? pick(2) ? "D" : "F# E+G Bb" : ""))
                score = withGraces(score, staff, voice, start, *graces);
            break;
        }
        case 19:
            score = withClef(score, staff, at, pick(2) ? std::optional(end) : std::nullopt, pick(5) ? std::optional(std::array{Clef::Treble, Clef::Alto, Clef::Tenor, Clef::Bass}[size_t(pick(4))]) : std::nullopt);
            break;
        case 20:
            if (auto changed = withPickup(score, Fraction(pick(20), 16)))
                score = std::move(*changed);
            break;
        case 21: {
            BarInfo& info = score.barInfo[size_t(at.bar)];
            info.repeatStart = pick(2);
            info.repeatEnd = pick(2) ? 2 + pick(3) : 0;
            info.endings = unsigned(pick(2) ? pick(8) : 0);
            info.signs = unsigned(pick(3) ? 0 : pick(16));
            info.jump = Jump(pick(3) ? 0 : pick(7));
            break;
        }
        case 22:
        case 23:
        case 24: {
            // A marking goes up or down, to another note, or away.
            const std::vector<MarkRef> all = marksIn(score, {staff, {0, 0}, {score.barCount(), 0}});
            if (all.empty())
                break;
            const MarkRef mark = all[size_t(pick(int(all.size())))];
            if (const int what = pick(6); what < 3)
                score = withLift(score, mark, pick(2 * mostLift + 1) - mostLift);
            else if (what < 5) {
                if (const auto to = nextPlace(score, mark, mark.voice, pick(2)))
                    score = withMarkMoved(score, mark, *to);
            } else
                score = withoutMark(score, mark);
            break;
        }
        case 25: {
            // One of the other signs, in place of the others of its kind.
            const unsigned sign = Tremolo1 << pick(14);
            score = mapNotes(score, {staff, at, end, 0, only}, [&](Event& e, int, Moment) {
                if (!(sign & arpeggios) || e.notes.size() > 1)
                    e.articulations = (e.articulations & ~groupOf(sign)) | sign;
            });
            break;
        }
        case 26:
            score = mapNotes(score, {staff, at, end, 0, only}, [&](Event& e, int, Moment) {
                if (e.articulations & ornaments)
                    (pick(2) ? e.ornamentAbove : e.ornamentBelow) = pick(3) ? std::optional(pick(3) - 1) : std::nullopt;
            });
            break;
        case 27: score = withLyrics(score, staff, voice, at, {"Ky-", "ri-", "e"}, 1 + pick(3)).score; break;
        case 28:
            if (auto fingered = withFingerings(score, staff, voice, at, pick(3) ? "1 2+4 _ p" : ""))
                score = std::move(fingered->score);
            break;
        case 29:
            score = pick(3) ? withLine(score, staff, at, end, Mark::Ottava, std::array{"8va", "8vb", "15ma", "15mb"}[size_t(pick(4))])
                            : withLine(score, staff, at, end, Mark::Pedal, "");
            break;
        case 30: score = withText(score, staff, at, pick(3) ? "pizz." : ""); break;
        case 31: score.barInfo[size_t(at.bar)].text = pick(3) ? "With energy" : ""; break;
        default: {
            std::vector<NewNote> notes;
            if (pick(4))
                notes.push_back({{pick(7), pick(5) - 2, 5}});
            if (!notes.empty() && pick(3) == 0)
                notes.push_back({{pick(7), 0, 6}});
            score = writeEvent(score, staff, voice, at, length, notes);
        }
        }
    }

private:
    Moment place()
    {
        const int bar = pick(score.barCount());
        const Fraction steps = score.barInfo[bar].length() * Fraction(32);
        return {bar, {pick(int(steps.num() / steps.den())), 32}};
    }
    Moment startAt(int staff, int voice, Moment at) const
    {
        Fraction start;
        eventAt(score, staff, voice, at, &start);
        return {at.bar, start};
    }
    Duration duration()
    {
        const NoteValue value = NoteValue(pick(6));
        return {value, pick(value == NoteValue::ThirtySecond ? 2 : 3)};
    }
    Fraction lengths() { return duration().length(); }

    std::mt19937 m_random;
};

} // namespace toccata
