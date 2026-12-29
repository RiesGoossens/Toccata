#pragma once
#include "model/edit.h"
#include "model/instruments.h"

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
        const Moment at = place();
        const Fraction length = lengths();
        const Moment end = advance(score, at, length);
        switch (pick(12)) {
        case 0: score = copyRange(score, {staff, at, end, pick(3 - staff)}, pick(3), place()); break;
        case 1: score = clearRange(score, {staff, at, end, pick(3 - staff)}); break;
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
            if (auto tied = toggleTie(score, staff, 0, at))
                score = std::move(*tied);
            break;
        case 7: {
            const int steps = pick(9) - 4;
            score = mapPitches(score, {staff, at, end}, [&](const Pitch& p, const BarInfo& bar) {
                return p.octave > 2 && p.octave < 8 ? transposeDiatonic(p, steps, bar.fifths) : Pitch{0, 0, 5};
            });
            break;
        }
        default: {
            std::vector<NewNote> notes;
            if (pick(4))
                notes.push_back({{pick(7), pick(5) - 2, 5}});
            if (!notes.empty() && pick(3) == 0)
                notes.push_back({{pick(7), 0, 6}});
            score = writeEvent(score, staff, 0, at, length, notes);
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
    Fraction lengths()
    {
        const NoteValue value = NoteValue(pick(6));
        return Duration{value, pick(value == NoteValue::ThirtySecond ? 2 : 3)}.length();
    }

    std::mt19937 m_random;
};

} // namespace toccata
