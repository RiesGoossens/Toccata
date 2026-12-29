#include "playback/sequence.h"

#include <algorithm>
#include <cmath>
#include <map>

namespace toccata {

double Sequence::timeAt(Moment at) const
{
    if (at.bar >= int(barLength.size()))
        return barStart.back();
    const double duration = barStart[at.bar + 1] - barStart[at.bar];
    return barStart[at.bar] + duration * (at.offset / barLength[at.bar]).toDouble();
}

Moment Sequence::momentAt(double seconds) const
{
    const auto after = std::upper_bound(barStart.begin(), barStart.end(), seconds);
    const int bar = std::clamp(int(after - barStart.begin()) - 1, 0, int(barLength.size()) - 1);
    const double duration = barStart[bar + 1] - barStart[bar];
    const double part = std::clamp((seconds - barStart[bar]) / duration, 0.0, 1.0);
    return {bar, barLength[bar] * Fraction(std::llround(part * 4096), 4096)};
}

Sequence makeSequence(const Score& score, Moment from)
{
    Sequence out;
    out.barStart.push_back(0);
    for (const BarInfo& info : score.barInfo) {
        out.barLength.push_back(info.length());
        out.barStart.push_back(out.barStart.back() + info.length().toDouble() * 4 * 60 / score.quartersPerMinute);
    }
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        out.programs.push_back(score.staves[staff]->instrument.midiProgram);
        int voices = 0;
        for (const BarPtr& bar : score.staves[staff]->bars)
            voices = std::max(voices, int(bar->voices.size()));
        for (int voice = 0; voice < voices; ++voice) {
            std::map<int, size_t> held; // key -> note that a tie continues
            for (int bar = from.bar; bar < score.barCount(); ++bar) {
                if (voice >= int(score.bar(staff, bar).voices.size()))
                    continue;
                Fraction t;
                for (const Event& event : score.bar(staff, bar).voices[voice].events) {
                    const Moment at{bar, t};
                    t += event.duration.length();
                    if (at < from)
                        continue;
                    std::map<int, size_t> stillHeld;
                    for (const Note& note : event.notes) {
                        const int key = note.pitch().midi();
                        const double end = out.timeAt({bar, t});
                        const auto tied = held.find(key);
                        size_t index;
                        if (tied != held.end()) {
                            index = tied->second;
                            out.notes[index].end = end;
                        } else {
                            index = out.notes.size();
                            out.notes.push_back({out.timeAt(at), end, staff, key});
                        }
                        if (note.tiedToNext)
                            stillHeld[key] = index;
                        out.length = std::max(out.length, end);
                    }
                    held = std::move(stillHeld);
                }
            }
        }
    }
    std::ranges::stable_sort(out.notes, {}, &PlayedNote::start);
    return out;
}

} // namespace toccata
