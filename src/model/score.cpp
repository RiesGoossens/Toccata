#include "model/score.h"

namespace toccata {

Fraction Duration::length() const
{
    const Fraction base(1, int64_t(1) << int(value));
    Fraction total = base;
    for (int i = 1; i <= dots; ++i)
        total += base * Fraction(1, int64_t(1) << i);
    return total;
}

std::optional<Duration> Duration::fromLength(Fraction length)
{
    for (int v = 0; v <= int(NoteValue::SixtyFourth); ++v) {
        for (int dots = 0; dots <= 2; ++dots) {
            const Duration d{NoteValue(v), dots};
            if (d.length() == length)
                return d;
        }
    }
    return std::nullopt;
}

int middleLine(Clef clef)
{
    switch (clef) {
    case Clef::Alto:
        return Pitch{0, 0, 4}.diatonic(); // C4
    case Clef::Treble:
        break;
    }
    return Pitch{6, 0, 4}.diatonic(); // B4
}

Instrument violin()
{
    return {"Violin", Clef::Treble, 40, 55, 100}; // G3 to E7
}

Instrument viola()
{
    return {"Viola", Clef::Alto, 41, 48, 88}; // C3 to E6
}

Score makeScore(const std::vector<Instrument>& instruments, int bars)
{
    Score score;
    score.barInfo.resize(bars);
    const auto emptyBar = std::make_shared<const Bar>();
    for (const Instrument& instrument : instruments) {
        score.staves.push_back(std::make_shared<const Staff>(
            Staff{score.nextId++, instrument, std::vector<BarPtr>(bars, emptyBar)}));
    }
    return score;
}

const Event* eventAt(const Score& score, int staff, int voice, Moment at, Fraction* startsAt)
{
    if (at.bar < 0 || at.bar >= score.barCount())
        return nullptr;
    const Bar& bar = score.bar(staff, at.bar);
    if (voice >= int(bar.voices.size()))
        return nullptr;
    Fraction t;
    for (const Event& event : bar.voices[voice].events) {
        const Fraction end = t + event.duration.length();
        if (at.offset < end) {
            if (startsAt)
                *startsAt = t;
            return &event;
        }
        t = end;
    }
    return nullptr;
}

std::optional<Moment> nextMoment(const Score& score, int staff, int voice, Moment from)
{
    if (from.bar >= score.barCount())
        return std::nullopt;
    Fraction start;
    if (const Event* event = eventAt(score, staff, voice, from, &start)) {
        const Fraction end = start + event->duration.length();
        if (end < score.barInfo[from.bar].length())
            return Moment{from.bar, end};
    }
    if (from.bar + 1 < score.barCount())
        return Moment{from.bar + 1, 0};
    return std::nullopt;
}

std::optional<Moment> previousMoment(const Score& score, int staff, int voice, Moment from)
{
    Fraction last;
    bool found = false;
    const auto scan = [&](int bar, Fraction before) {
        const Bar& b = score.bar(staff, bar);
        Fraction t;
        if (voice >= int(b.voices.size()) || b.voices[voice].events.empty()) {
            found = t < before;
            last = t;
            return;
        }
        for (const Event& event : b.voices[voice].events) {
            if (t >= before)
                break;
            last = t;
            found = true;
            t += event.duration.length();
        }
    };
    if (from.bar < score.barCount())
        scan(from.bar, from.offset);
    if (found)
        return Moment{from.bar, last};
    if (from.bar == 0)
        return std::nullopt;
    scan(from.bar - 1, score.barInfo[from.bar - 1].length());
    return Moment{from.bar - 1, last};
}

Moment advance(const Score& score, Moment from, Fraction length)
{
    from.offset += length;
    while (from.bar < score.barCount() && from.offset >= score.barInfo[from.bar].length()) {
        from.offset -= score.barInfo[from.bar].length();
        ++from.bar;
    }
    return from;
}

Fraction distance(const Score& score, Moment from, Moment to)
{
    Fraction total = to.offset - from.offset;
    for (int bar = from.bar; bar < to.bar; ++bar)
        total += score.barInfo[bar].length();
    return total;
}

std::string describeStaff(const Score& score, int staff, int voice)
{
    std::string out;
    for (int bar = 0; bar < score.barCount(); ++bar) {
        if (bar > 0)
            out += " | ";
        const Bar& b = score.bar(staff, bar);
        if (voice >= int(b.voices.size()) || b.voices[voice].events.empty()) {
            out += "-";
            continue;
        }
        bool first = true;
        for (const Event& event : b.voices[voice].events) {
            if (!first)
                out += " ";
            first = false;
            if (event.isRest())
                out += "r";
            if (event.notes.size() > 1)
                out += "[";
            for (size_t i = 0; i < event.notes.size(); ++i) {
                out += (i ? " " : "") + event.notes[i].pitch().name();
                if (event.notes[i].tiedToNext)
                    out += "~";
            }
            if (event.notes.size() > 1)
                out += "]";
            out += "/" + std::to_string(1 << int(event.duration.value));
            out.append(event.duration.dots, '.');
        }
    }
    return out;
}

} // namespace toccata
