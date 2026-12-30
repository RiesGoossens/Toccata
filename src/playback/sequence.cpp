#include "playback/sequence.h"

#include "model/edit.h"
#include "model/notation.h"
#include "model/repeats.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <numeric>

namespace toccata {

double Sequence::timeAt(Moment at) const
{
    const size_t i = size_t(std::ranges::find(order, at.bar) - order.begin());
    if (i == order.size())
        return barStart.back();
    const double duration = barStart[i + 1] - barStart[i];
    return barStart[i] + duration * (at.offset / barLength[i]).toDouble();
}

Moment Sequence::momentAt(double seconds) const
{
    const auto after = std::upper_bound(barStart.begin(), barStart.end(), seconds);
    const int i = std::clamp(int(after - barStart.begin()) - 1, 0, int(barLength.size()) - 1);
    const double duration = barStart[i + 1] - barStart[i];
    const double part = std::clamp((seconds - barStart[i]) / duration, 0.0, 1.0);
    return {order[i], barLength[i] * Fraction(std::llround(part * 4096), 4096)};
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

// The bars in this order, with their times but without notes.
Sequence timesOf(const Score& score, std::vector<int> order)
{
    std::vector<double> tempos;
    for (const BarInfo& info : score.barInfo)
        tempos.push_back(info.tempo > 0 ? info.tempo : tempos.empty() ? 100 : tempos.back());
    Sequence out;
    out.barStart.push_back(0);
    for (int bar : order) {
        const Fraction length = score.barInfo[bar].length();
        out.barLength.push_back(length);
        out.barStart.push_back(out.barStart.back() + length.toDouble() * 4 * 60 / tempos[bar]);
    }
    out.order = std::move(order);
    return out;
}

// How long each grace note before a note sounds. Together they take at most half of the note.
std::vector<double> graceTimes(const Event& event, double length)
{
    std::vector<double> out;
    double total = 0;
    for (const Grace& grace : event.graces) {
        out.push_back(grace.slash ? 0.07 : event.graces.size() == 1 ? length / 2 : 0.09);
        total += out.back();
    }
    for (double& t : out)
        t *= std::min(1.0, length / 2 / total);
    return out;
}

// What an ornament plays: steps above or below the note, each this long. The last one is the note
// itself, for the rest of its length.
std::vector<std::pair<int, double>> figureOf(unsigned articulations, double length)
{
    const double quick = std::min(0.08, length / 4);
    const double slow = std::min(0.13, length / 5);
    if (articulations & Trill) {
        const int pairs = std::max(1, int(length / 0.18));
        std::vector<std::pair<int, double>> out;
        for (int i = 0; i < 2 * pairs; ++i)
            out.push_back({i % 2, length / (2 * pairs + 1)});
        return out;
    }
    if (articulations & ShortTrill)
        return {{0, quick}, {1, quick}};
    if (articulations & Mordent)
        return {{0, quick}, {-1, quick}};
    if (articulations & Turn)
        return {{1, slow}, {0, slow}, {-1, slow}};
    if (articulations & InvertedTurn)
        return {{-1, slow}, {0, slow}, {1, slow}};
    return {};
}

// The key that sounds some steps from a note, with the accidentals that hold there.
int keyBeside(const Score& score, int staff, Moment at, const Pitch& pitch, int steps)
{
    if (steps == 0)
        return pitch.midi();
    const int position = score.written(staff, at.bar, pitch).diatonic() + steps;
    const int key = score.sounding(staff, at.bar, Pitch::fromDiatonic(position, alterInForce(score, staff, at, position))).midi();
    return std::clamp(key, 0, 127);
}

} // namespace

Sequence makeSequence(const Score& score, Moment from)
{
    std::vector<int> all(size_t(score.barCount()));
    std::iota(all.begin(), all.end(), 0);
    const Sequence written = timesOf(score, all);
    std::vector<int> order = playOrder(score);
    if (std::ranges::find(order, from.bar) == order.end())
        order = all;
    const size_t first = size_t(std::ranges::find(order, from.bar) - order.begin());
    Sequence out = timesOf(score, std::move(order));
    for (int staff = 0; staff < score.staffCount(); ++staff) {
        out.programs.push_back(score.staves[staff]->instrument.midiProgram);
        const Dynamics dynamics(score, staff, written);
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
            for (size_t place = first; place < out.order.size(); ++place) {
                const int bar = out.order[place];
                if (place > first && bar <= out.order[place - 1]) {
                    // Ties and slurs lead to the next bar on the page, not back to an earlier one.
                    held.clear();
                    slurred = false;
                }
                if (voice >= int(score.bar(staff, bar).voices.size()))
                    continue;
                Fraction t;
                for (const Event& event : score.bar(staff, bar).voices[voice].events) {
                    const Moment at{bar, t};
                    t += event.length();
                    if (place == first && at < from)
                        continue;
                    std::map<int, Held> stillHeld;
                    if (event.slurEnd)
                        slurred = false;
                    slurred = slurred || event.slurStart;
                    const double second = (out.barStart[place + 1] - out.barStart[place]) / out.barLength[place].toDouble();
                    double start = out.barStart[place] + second * at.offset.toDouble();
                    const double full = out.barStart[place] + second * t.toDouble();
                    float loudness = dynamics.at(written.timeAt(at));
                    if (event.articulations & (Accent | Marcato))
                        loudness = std::min(1.0f, loudness * 1.25f);
                    const std::vector<double> small = graceTimes(event, full - start);
                    for (size_t i = 0; i < small.size(); ++i) {
                        for (const Note& note : event.graces[i].notes)
                            out.notes.push_back({start, start + small[i], staff, voice, note.pitch().midi(), loudness, true});
                        start += small[i];
                    }
                    for (const Note& note : event.notes) {
                        const int key = note.pitch().midi();
                        auto tied = held.find(key);
                        double begin = start;
                        if (&note == &event.notes.back()) {
                            for (const auto& [steps, length] : figureOf(event.articulations, full - start)) {
                                out.notes.push_back({begin, begin + length, staff, voice, keyBeside(score, staff, at, note.pitch(), steps), loudness, true});
                                begin += length;
                                tied = held.end(); // it starts anew
                            }
                        }
                        Held now{out.notes.size(), event.articulations};
                        if (tied != held.end()) {
                            now = {tied->second.note, tied->second.articulations | event.articulations};
                            out.notes[now.note].slurred = slurred;
                        } else {
                            out.notes.push_back({begin, full, staff, voice, key, loudness, slurred});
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
