#include "playback/sequence.h"

#include "model/notation.h"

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

namespace {

// How loud the music of one instrument is over time, from its dynamics.
class Dynamics {
public:
    Dynamics(const Score& score, int staff, const Sequence& times)
    {
        // The two staves of a piano share theirs.
        const auto [first, last] = stavesOfPart(score, staff);
        for (int s = first; s <= last; ++s) {
            for (int bar = 0; bar < score.barCount(); ++bar) {
                for (const Mark& mark : score.bar(s, bar).marks) {
                    const double at = times.timeAt({bar, mark.at});
                    if (mark.isHairpin())
                        m_hairpins.push_back({at, times.timeAt(advance(score, {bar, mark.at}, mark.length)), mark.kind == Mark::Crescendo});
                    else if (mark.kind == Mark::Dynamic && mark.text == "sfz")
                        m_accents.push_back(at); // only for the notes that start here
                    else if (mark.kind == Mark::Dynamic)
                        m_levels[at] = levelOf(mark.text);
                }
            }
        }
        std::ranges::stable_sort(m_hairpins, {}, &Hairpin::start);
        // After a hairpin comes the dynamic that is written there, or else one level more or less.
        for (Hairpin& h : m_hairpins) {
            h.from = levelAt(h.start);
            const auto next = m_levels.lower_bound(h.end - 0.001);
            const bool written = next != m_levels.end() && next->first < h.end + 0.001;
            h.to = written ? next->second : std::clamp(h.from + (h.louder ? step : -step), 0.2f, 1.0f);
            m_levels.emplace(h.end, h.to);
        }
    }

    float at(double time) const
    {
        const bool accent = std::ranges::any_of(m_accents, [&](double a) { return std::abs(a - time) < 0.001; });
        return accent ? std::max(0.85f, plain(time)) : plain(time);
    }

private:
    float plain(double time) const
    {
        for (const Hairpin& h : m_hairpins) {
            if (time >= h.start && time < h.end)
                return h.from + (h.to - h.from) * float((time - h.start) / (h.end - h.start));
        }
        return levelAt(time);
    }

    static constexpr float step = 0.12f;
    struct Hairpin {
        double start;
        double end;
        bool louder;
        float from = 0;
        float to = 0;
    };

    static float levelOf(const std::string& text)
    {
        const auto& all = dynamicLevels();
        const auto found = std::ranges::find(all, text);
        return found == all.end() ? 0.7f : 0.22f + step * float(found - all.begin()) - (found - all.begin() == 7 ? 0.06f : 0);
    }
    float levelAt(double time) const
    {
        const auto after = m_levels.upper_bound(time + 0.001);
        return after == m_levels.begin() ? 0.7f : std::prev(after)->second;
    }

    std::map<double, float> m_levels;
    std::vector<Hairpin> m_hairpins;
    std::vector<double> m_accents;
};

} // namespace

Sequence makeSequence(const Score& score, Moment from)
{
    Sequence out;
    out.barStart.push_back(0);
    double tempo = 100;
    for (const BarInfo& info : score.barInfo) {
        if (info.tempo > 0)
            tempo = info.tempo;
        out.barLength.push_back(info.length());
        out.barStart.push_back(out.barStart.back() + info.length().toDouble() * 4 * 60 / tempo);
    }
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        out.programs.push_back(score.staves[staff]->instrument.midiProgram);
        const Dynamics dynamics(score, staff, out);
        int voices = 0;
        for (const BarPtr& bar : score.staves[staff]->bars)
            voices = std::max(voices, int(bar->voices.size()));
        for (int voice = 0; voice < voices; ++voice) {
            struct Held {
                size_t note;
                unsigned articulations;
            };
            std::map<int, Held> held; // key -> note that a tie continues
            bool slurred = false;
            for (int bar = from.bar; bar < score.barCount(); ++bar) {
                if (voice >= int(score.bar(staff, bar).voices.size()))
                    continue;
                Fraction t;
                for (const Event& event : score.bar(staff, bar).voices[voice].events) {
                    const Moment at{bar, t};
                    t += event.length();
                    if (at < from)
                        continue;
                    std::map<int, Held> stillHeld;
                    if (event.slurEnd)
                        slurred = false;
                    slurred = slurred || event.slurStart;
                    const double start = out.timeAt(at);
                    const double full = out.timeAt({bar, t});
                    float loudness = dynamics.at(start);
                    if (event.articulations & (Accent | Marcato))
                        loudness = std::min(1.0f, loudness * 1.25f);
                    for (const Note& note : event.notes) {
                        const int key = note.pitch().midi();
                        const auto tied = held.find(key);
                        Held now{out.notes.size(), event.articulations};
                        if (tied != held.end()) {
                            now = {tied->second.note, tied->second.articulations | event.articulations};
                            out.notes[now.note].slurred = slurred;
                        } else {
                            out.notes.push_back({start, full, staff, voice, key, loudness, slurred});
                        }
                        // Short notes stop early, counted over everything that is tied together.
                        PlayedNote& played = out.notes[now.note];
                        const double part = note.tiedToNext ? 1 : now.articulations & Staccato ? 0.5 : now.articulations & Marcato ? 0.75 : 1;
                        played.end = played.start + (full - played.start) * part;
                        if (note.tiedToNext)
                            stillHeld[key] = now;
                        out.length = std::max(out.length, full);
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
