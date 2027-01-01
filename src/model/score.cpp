#include "model/score.h"

#include "model/instruments.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <map>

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

int octavesOf(const std::string& ottava)
{
    static const std::map<std::string, int> octaves = {{"8va", 1}, {"8vb", -1}, {"15ma", 2}, {"15mb", -2}};
    const auto found = octaves.find(ottava);
    return found == octaves.end() ? 0 : found->second;
}

int middleLine(Clef clef)
{
    switch (clef) {
    case Clef::Alto:
        return Pitch{0, 0, 4}.diatonic(); // C4
    case Clef::Tenor:
        return Pitch{5, 0, 3}.diatonic(); // A3
    case Clef::Bass:
        return Pitch{1, 0, 3}.diatonic(); // D3
    case Clef::Treble:
    case Clef::Treble8Below: // counted as written, an octave above the sound
        break;
    }
    return Pitch{6, 0, 4}.diatonic(); // B4
}

Instrument violin()
{
    return *instrumentById("violin");
}

Instrument viola()
{
    return *instrumentById("viola");
}

Score makeScore(const std::vector<Instrument>& instruments, int bars, const BarInfo& info)
{
    Score score;
    score.barInfo.resize(bars, info);
    if (bars > 0 && info.tempo == 0)
        score.barInfo[0].tempo = 100;
    for (int bar = 1; bar < bars; ++bar)
        score.barInfo[bar].tempo = 0;
    const auto emptyBar = std::make_shared<const Bar>();
    std::map<std::string, int> total;
    std::map<std::string, int> seen;
    for (const Instrument& instrument : instruments)
        ++total[instrument.name];
    for (Instrument instrument : instruments) {
        if (total[instrument.name] > 1) {
            const std::string number = std::to_string(++seen[instrument.name]);
            instrument.name += " " + number;
        }
        const Id part = score.nextId++;
        const auto add = [&] {
            score.staves.push_back(std::make_shared<const Staff>(
                Staff{score.nextId++, part, instrument, std::vector<BarPtr>(bars, emptyBar)}));
        };
        add();
        if (instrument.twoStaves) {
            instrument.clef = Clef::Bass;
            add();
        }
    }
    return score;
}

std::optional<int> keyFromText(const std::string& text)
{
    std::string s;
    for (char c : text) {
        if (c != ' ')
            s += c >= 'A' && c <= 'Z' ? char(c + 'a' - 'A') : c;
    }
    const size_t step = s.empty() ? std::string::npos : std::string("fcgdaeb").find(s[0]);
    if (step == std::string::npos)
        return std::nullopt;
    int fifths = int(step) - 1;
    size_t i = 1;
    if (i < s.size() && (s[i] == '#' || s[i] == 'b'))
        fifths += s[i++] == '#' ? 7 : -7;
    const std::string kind = s.substr(i);
    if (kind == "m" || kind == "min" || kind == "minor")
        fifths -= 3;
    else if (!kind.empty() && kind != "maj" && kind != "major")
        return std::nullopt;
    if (fifths < -7 || fifths > 7)
        return std::nullopt;
    return fifths;
}

std::optional<BarInfo> timeFromText(const std::string& text)
{
    std::string s;
    std::ranges::copy_if(text, std::back_inserter(s), [](char c) { return c != ' '; });
    BarInfo info;
    const char* end = s.data() + s.size();
    const auto [slash, error] = std::from_chars(s.data(), end, info.beats);
    if (error != std::errc() || slash == end || *slash != '/')
        return std::nullopt;
    const auto [stop, error2] = std::from_chars(slash + 1, end, info.beatUnit);
    if (error2 != std::errc() || stop != end || !info.isValid())
        return std::nullopt;
    return info;
}

bool BarInfo::isValid() const
{
    return beats >= 1 && beats <= 32 && fifths >= -7 && fifths <= 7 && shorter >= Fraction(0) && shorter < fullLength()
        && (beatUnit == 1 || beatUnit == 2 || beatUnit == 4 || beatUnit == 8 || beatUnit == 16);
}

std::vector<Fraction> BarInfo::beatStarts() const
{
    // Sizes of the beats, counted in the note value that the bar is made of.
    std::vector<int> groups;
    int unit = beatUnit;
    if (beatUnit <= 4) {
        unit = 4;
        groups.assign(size_t(beats * 4 / beatUnit), 1);
    } else {
        for (int left = beats; left > 0;) {
            const int quarter = beatUnit / 4;
            int size = beats % 3 == 0 ? 3 : quarter;
            if (beats % 3 != 0 && beatUnit == 8 && left == 3)
                size = 3; // 5/8 is 2+3, 7/8 is 2+2+3
            groups.push_back(std::min(size, left));
            left -= groups.back();
        }
    }
    std::vector<Fraction> starts;
    const Fraction missing = pickup ? fullLength() - length() : Fraction(0);
    int at = 0;
    for (int size : groups) {
        const Fraction start = Fraction(at, unit) - missing;
        at += size;
        if (start < Fraction(0) && Fraction(at, unit) > missing)
            starts.push_back(0); // the rest of a beat
        else if (start >= Fraction(0) && start < length())
            starts.push_back(start);
    }
    return starts;
}

bool Score::isSameVersion(const Score& other) const
{
    return staves == other.staves && barInfo == other.barInfo && title == other.title && composer == other.composer
        && concertPitch == other.concertPitch;
}

Score::Interval Score::transposition(int staff, int bar) const
{
    const Instrument& i = staves[staff]->instrument;
    // Octaves stay, as for a double bass: at sounding pitch it would leave the staff.
    if (concertPitch && i.writtenSemitones % 12 != 0)
        return {0, 0};
    const int fifths = barInfo[std::clamp(bar, 0, barCount() - 1)].fifths + 7 * i.writtenSemitones - 12 * i.writtenSteps;
    // F sharp rather than G flat, and so on, where the key would have more than seven accidentals.
    return {i.writtenSteps + (fifths > 7 ? 1 : fifths < -7 ? -1 : 0), i.writtenSemitones};
}

Pitch Score::written(int staff, int bar, const Pitch& sounding) const
{
    const Interval i = transposition(staff, bar);
    return transposeBy(sounding, i.steps, i.semitones);
}

Pitch Score::sounding(int staff, int bar, const Pitch& written) const
{
    const Interval i = transposition(staff, bar);
    return transposeBy(written, -i.steps, -i.semitones);
}

int Score::writtenFifths(int staff, int bar) const
{
    const Interval i = transposition(staff, bar);
    return barInfo[std::clamp(bar, 0, barCount() - 1)].fifths + 7 * i.semitones - 12 * i.steps;
}

double Score::tempoAt(int bar) const
{
    for (int b = std::min(bar, barCount() - 1); b > 0; --b) {
        if (barInfo[b].tempo > 0)
            return barInfo[b].tempo;
    }
    return barInfo[0].tempo;
}

std::string Score::rehearsalMark(int bar) const
{
    if (!barInfo[bar].rehearsal)
        return {};
    const auto before = std::count_if(barInfo.begin(), barInfo.begin() + bar, [](const BarInfo& i) { return i.rehearsal; });
    return std::string(size_t(before / 26 + 1), char('A' + before % 26));
}

int Score::barNumber(int bar) const
{
    const auto end = barInfo.begin() + std::min(bar + 1, barCount());
    return int(std::count_if(barInfo.begin(), end, [](const BarInfo& i) { return !i.pickup; }));
}

std::optional<int> Score::barWithNumber(int number) const
{
    int now = 0;
    for (int bar = 0; bar < barCount(); ++bar) {
        now += !barInfo[bar].pickup;
        if (now == number)
            return bar;
    }
    return std::nullopt;
}

std::string Score::barName(int bar) const
{
    const int number = barNumber(bar);
    return number == 0 ? "the pickup bar" : "bar " + std::to_string(number);
}

Clef Score::clefAt(int staff, const Moment& at) const
{
    for (int bar = std::min(at.bar, barCount() - 1); bar >= 0; --bar) {
        const std::vector<ClefChange>& clefs = this->bar(staff, bar).clefs;
        for (size_t i = clefs.size(); i-- > 0;) {
            if (Moment{bar, clefs[i].at} <= at)
                return clefs[i].clef;
        }
    }
    return staves[staff]->instrument.clef;
}

Clef Score::clefBefore(int staff, const Moment& at) const
{
    for (int bar = std::min(at.bar, barCount() - 1); bar >= 0; --bar) {
        const std::vector<ClefChange>& clefs = this->bar(staff, bar).clefs;
        for (size_t i = clefs.size(); i-- > 0;) {
            if (Moment{bar, clefs[i].at} < at)
                return clefs[i].clef;
        }
    }
    return staves[staff]->instrument.clef;
}

int Score::middleLineWith(int staff, Clef clef) const
{
    // The instrument's own clef decides whether written pitches are an octave above the sound because
    // of the 8 below the clef. Under another clef that octave is not on the page, and the reverse.
    const auto octave = [](Clef c) { return c == Clef::Treble8Below ? 7 : 0; };
    return middleLine(clef) + octave(staves[staff]->instrument.clef) - octave(clef);
}

int Score::octavesAt(int staff, const Moment& at) const
{
    Fraction back = at.offset; // from the start of the bar to the moment
    for (int bar = std::min(at.bar, barCount() - 1); bar >= 0; --bar) {
        const std::vector<Mark>& marks = this->bar(staff, bar).marks;
        for (size_t i = marks.size(); i-- > 0;) {
            if (marks[i].kind == Mark::Ottava && marks[i].at <= back && back < marks[i].at + marks[i].length)
                return octavesOf(marks[i].text);
        }
        if (bar > 0)
            back += barInfo[bar - 1].length();
    }
    return 0;
}

int Score::middleLineAt(int staff, const Moment& at) const
{
    return middleLineWith(staff, clefAt(staff, at)) + 7 * octavesAt(staff, at);
}

std::string Score::staffName(int staff) const
{
    const Staff& s = *staves[staff];
    if (!s.instrument.twoStaves)
        return s.instrument.name;
    const bool upper = staff + 1 < staffCount() && staves[staff + 1]->part == s.part;
    return s.instrument.name + (upper ? ", right hand" : ", left hand");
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
        const Fraction end = t + event.length();
        if (at.offset < end) {
            if (startsAt)
                *startsAt = t;
            return &event;
        }
        t = end;
    }
    return nullptr;
}

std::optional<std::pair<Fraction, Fraction>> tripletAt(const Score& score, int staff, int voice, Moment at)
{
    const Event* event = eventAt(score, staff, voice, at);
    if (!event || !event->triplet)
        return std::nullopt;
    std::optional<Fraction> start;
    Fraction t;
    Fraction end;
    for (const Event& e : score.bar(staff, at.bar).voices[voice].events) {
        if (e.triplet == event->triplet && !start)
            start = t;
        t += e.length();
        if (e.triplet == event->triplet)
            end = t;
    }
    return std::pair(*start, end);
}

std::optional<Moment> nextMoment(const Score& score, int staff, int voice, Moment from)
{
    if (from.bar >= score.barCount())
        return std::nullopt;
    Fraction start;
    if (const Event* event = eventAt(score, staff, voice, from, &start)) {
        const Fraction end = start + event->length();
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
            t += event.length();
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
        Id triplet = 0;
        for (const Event& event : b.voices[voice].events) {
            if (triplet && event.triplet != triplet)
                out += "}";
            if (!first)
                out += " ";
            first = false;
            if (event.triplet && event.triplet != triplet)
                out += event.tupletNotes == 3 ? "{" : "{" + std::to_string(event.tupletNotes) + ":";
            triplet = event.triplet;
            if (!event.graces.empty()) {
                out += "<";
                for (size_t g = 0; g < event.graces.size(); ++g) {
                    out += g ? " " : "";
                    for (size_t i = 0; i < event.graces[g].notes.size(); ++i)
                        out += (i ? "+" : "") + event.graces[g].notes[i].pitch().name();
                }
                out += ">";
            }
            if (event.slurStart)
                out += "(";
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
            if (event.slurEnd)
                out += ")";
        }
        if (triplet)
            out += "}";
    }
    return out;
}

} // namespace toccata
