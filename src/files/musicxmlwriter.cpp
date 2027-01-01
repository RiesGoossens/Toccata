#include "files/musicxml.h"

#include "files/musicxmlnames.h"
#include "model/notation.h"
#include "model/repeats.h"

#include <algorithm>
#include <map>
#include <pugixml.hpp>
#include <sstream>

namespace toccata {
namespace {

using pugi::xml_node;
using namespace musicxml;

// Fine enough for a 64th in a triplet or a quintuplet.
constexpr int divisions = 240; // to a quarter

int ticks(Fraction time) { return int((time * Fraction(4 * divisions)).num()); }

xml_node add(xml_node parent, const char* name) { return parent.append_child(name); }
void add(xml_node parent, const char* name, const std::string& text) { parent.append_child(name).text().set(text.c_str()); }
void add(xml_node parent, const char* name, int number) { parent.append_child(name).text().set(number); }

std::string plain(double number)
{
    std::stringstream out;
    out << number;
    return out.str();
}

class Writer {
public:
    explicit Writer(const Score& score) : m_score(score) { m_score.concertPitch = false; }

    std::string write()
    {
        xml_node head = m_xml.append_child(pugi::node_declaration);
        head.append_attribute("version") = "1.0";
        head.append_attribute("encoding") = "UTF-8";
        m_xml.append_child(pugi::node_doctype)
            .set_value("score-partwise PUBLIC \"-//Recordare//DTD MusicXML 4.0 Partwise//EN\" \"http://www.musicxml.org/dtds/partwise.dtd\"");
        xml_node root = m_xml.append_child("score-partwise");
        root.append_attribute("version") = "4.0";
        if (!m_score.title.empty())
            add(add(root, "work"), "work-title", m_score.title);
        xml_node about = add(root, "identification");
        if (!m_score.composer.empty()) {
            xml_node creator = add(about, "creator");
            creator.append_attribute("type") = "composer";
            creator.text().set(m_score.composer.c_str());
        }
        add(add(about, "encoding"), "software", "Toccata");

        xml_node list = add(root, "part-list");
        std::vector<std::pair<int, int>> parts;
        for (int staff = 0; staff < m_score.staffCount(); staff = parts.back().second + 1) {
            parts.push_back(stavesOfPart(m_score, staff));
            const Instrument& instrument = m_score.staves[size_t(staff)]->instrument;
            const std::string id = "P" + std::to_string(parts.size());
            xml_node part = add(list, "score-part");
            part.append_attribute("id") = id.c_str();
            add(part, "part-name", instrument.name);
            xml_node sound = add(part, "score-instrument");
            sound.append_attribute("id") = (id + "-I1").c_str();
            add(sound, "instrument-name", instrument.name);
            xml_node midi = add(part, "midi-instrument");
            midi.append_attribute("id") = (id + "-I1").c_str();
            // Channel 10 is for drums.
            const int channel = int(parts.size() - 1) % 15 + 1;
            add(midi, "midi-channel", channel < 10 ? channel : channel + 1);
            add(midi, "midi-program", instrument.midiProgram + 1);
        }
        for (size_t i = 0; i < parts.size(); ++i) {
            xml_node part = add(root, "part");
            part.append_attribute("id") = ("P" + std::to_string(i + 1)).c_str();
            writePart(part, parts[i].first, parts[i].second, i == 0);
        }
        std::stringstream out;
        m_xml.save(out, " ", pugi::format_default, pugi::encoding_utf8);
        return out.str();
    }

private:
    // Something that stands at a moment and is not a note.
    struct Sign {
        Fraction at;
        const Mark* mark;
        bool end = false; // of a hairpin, an 8va line or a pedal
        int number = 1;
    };

    void writePart(xml_node part, int first, int last, bool withTempo)
    {
        std::vector<std::map<int, std::vector<Sign>>> signs;
        for (int staff = first; staff <= last; ++staff)
            signs.push_back(signsOf(staff, staff - first, last - first + 1));
        m_sung.clear();
        // Its lower octave is in the clef, not in the notes.
        m_octave = m_score.staves[size_t(first)]->instrument.clef == Clef::Treble8Below ? 1 : 0;
        for (int bar = 0; bar < m_score.barCount(); ++bar) {
            xml_node measure = add(part, "measure");
            const bool pickup = m_score.barInfo[size_t(bar)].pickup;
            const std::string number = std::to_string(m_score.barNumber(bar));
            measure.append_attribute("number") = (pickup && bar > 0 ? "X" + number : number).c_str();
            if (pickup)
                measure.append_attribute("implicit") = "yes";
            writeLeftBarline(measure, bar);
            writeAttributes(measure, first, last, bar);
            if (withTempo)
                writeTempo(measure, bar);
            const Fraction length = m_score.barInfo[size_t(bar)].length();
            bool isFirst = true;
            for (int staff = first; staff <= last; ++staff) {
                const Bar& music = m_score.bar(staff, bar);
                for (int voice = 0; voice < int(music.voices.size()); ++voice) {
                    const std::vector<Event>& events = music.voices[size_t(voice)].events;
                    if (events.empty() && voice > 0)
                        continue;
                    if (!isFirst)
                        add(add(measure, "backup"), "duration", ticks(length));
                    isFirst = false;
                    m_number = first == last ? 0 : staff - first + 1;
                    m_voice = 4 * (staff - first) + voice;
                    writeVoice(measure, staff, bar, events, voice == 0 ? signs[size_t(staff - first)][bar] : std::vector<Sign>());
                }
            }
            if (withTempo)
                writeSignsAfter(measure, bar);
            writeRightBarline(measure, bar);
        }
    }

    void writeEnding(xml_node line, unsigned endings, const char* type)
    {
        xml_node node = add(line, "ending");
        node.append_attribute("number") = endingsText(endings).c_str();
        node.append_attribute("type") = type;
    }

    void writeLeftBarline(xml_node measure, int bar)
    {
        const BarInfo& info = m_score.barInfo[size_t(bar)];
        const bool ending = info.endings && barsOfEnding(m_score, bar).first == bar;
        if (!info.repeatStart && !ending)
            return;
        xml_node line = add(measure, "barline");
        line.append_attribute("location") = "left";
        if (info.repeatStart)
            add(line, "bar-style", "heavy-light");
        if (ending)
            writeEnding(line, info.endings, "start");
        if (info.repeatStart)
            add(line, "repeat").append_attribute("direction") = "forward";
    }

    void writeRightBarline(xml_node measure, int bar)
    {
        const BarInfo& info = m_score.barInfo[size_t(bar)];
        const bool last = bar == m_score.barCount() - 1;
        const bool ending = info.endings && barsOfEnding(m_score, bar).second == bar + 1;
        if (!last && !ending && !info.repeatEnd)
            return;
        xml_node line = add(measure, "barline");
        line.append_attribute("location") = "right";
        if (last || info.repeatEnd)
            add(line, "bar-style", "light-heavy");
        if (ending)
            writeEnding(line, info.endings, info.repeatEnd ? "stop" : "discontinue");
        if (info.repeatEnd) {
            xml_node repeat = add(line, "repeat");
            repeat.append_attribute("direction") = "backward";
            if (info.repeatEnd > 2)
                repeat.append_attribute("times") = info.repeatEnd;
        }
    }

    // Each sign says in words or as a symbol what players see, and in an attribute what programs play.
    void writeSignsAfter(xml_node measure, int bar)
    {
        const BarInfo& info = m_score.barInfo[size_t(bar)];
        const auto words = [&](const std::string& text, const char* attribute, const char* value) {
            xml_node node = direction(measure, "above");
            add(add(node, "direction-type"), "words", text);
            add(node, "sound").append_attribute(attribute) = value;
        };
        if (info.signs & ToCoda)
            words(signText(ToCoda), "tocoda", "coda");
        if (info.signs & Fine)
            words(signText(Fine), "fine", "yes");
        if (info.jump == Jump::DaCapo || info.jump == Jump::DaCapoAlFine || info.jump == Jump::DaCapoAlCoda)
            words(jumpText(info.jump), "dacapo", "yes");
        else if (info.jump != Jump::None)
            words(jumpText(info.jump), "dalsegno", "segno");
    }

    // The marks of a staff by bar, and the ends of its hairpins and lines. Those at the same time need
    // different numbers, also those on the other staff of the part.
    std::map<int, std::vector<Sign>> signsOf(int staff, int place, int staves) const
    {
        std::map<int, std::vector<Sign>> out;
        std::map<Mark::Kind, std::vector<Moment>> ends; // of the last one with each number
        for (int bar = 0; bar < m_score.barCount(); ++bar) {
            for (const Mark& mark : m_score.bar(staff, bar).marks) {
                if (!mark.hasLength()) {
                    out[bar].push_back({mark.at, &mark});
                    continue;
                }
                std::vector<Moment>& open = ends[mark.isHairpin() ? Mark::Crescendo : mark.kind];
                const Moment start{bar, mark.at};
                const size_t number = size_t(std::ranges::find_if(open, [&](const Moment& m) { return m <= start; }) - open.begin());
                if (number == open.size())
                    open.push_back({});
                Moment end = std::min(advance(m_score, start, mark.length), Moment{m_score.barCount(), 0});
                open[number] = end;
                if (end.offset == Fraction(0))
                    end = {end.bar - 1, m_score.barInfo[size_t(end.bar - 1)].length()};
                const int unique = int(number) * staves + place + 1;
                out[bar].push_back({mark.at, &mark, false, unique});
                out[end.bar].push_back({end.offset, &mark, true, unique});
            }
        }
        for (auto& [bar, list] : out)
            std::ranges::stable_sort(list, {}, [](const Sign& s) { return std::pair(s.at, !s.end); });
        return out;
    }

    void writeAttributes(xml_node measure, int first, int last, int bar)
    {
        const BarInfo& info = m_score.barInfo[size_t(bar)];
        const BarInfo* before = bar > 0 ? &m_score.barInfo[size_t(bar - 1)] : nullptr;
        const bool key = !before || before->fifths != info.fifths;
        const bool time = !before || !before->sameTime(info);
        if (!key && !time)
            return;
        xml_node attributes = add(measure, "attributes");
        if (!before)
            add(attributes, "divisions", divisions);
        if (key)
            add(add(attributes, "key"), "fifths", m_score.writtenFifths(first, bar));
        if (time) {
            xml_node node = add(attributes, "time");
            add(node, "beats", info.beats);
            add(node, "beat-type", info.beatUnit);
        }
        if (before)
            return;
        if (last > first)
            add(attributes, "staves", last - first + 1);
        for (int staff = first; staff <= last; ++staff) {
            writeClef(attributes, m_score.clefAt(staff, {0, 0}), last > first ? staff - first + 1 : 0);
        }
        const Instrument& instrument = m_score.staves[size_t(first)]->instrument;
        const int steps = instrument.writtenSteps - 7 * m_octave;
        const int semitones = instrument.writtenSemitones - 12 * m_octave;
        if (steps != 0 || semitones != 0) {
            xml_node node = add(attributes, "transpose");
            add(node, "diatonic", -steps % 7);
            add(node, "chromatic", -semitones % 12);
            if (steps / 7 != 0)
                add(node, "octave-change", -steps / 7);
        }
    }

    static void writeClef(xml_node attributes, Clef clef, int number)
    {
        xml_node node = add(attributes, "clef");
        if (number > 0)
            node.append_attribute("number") = number;
        add(node, "sign", clef == Clef::Bass ? "F" : clef == Clef::Alto || clef == Clef::Tenor ? "C" : "G");
        add(node, "line", clef == Clef::Bass || clef == Clef::Tenor ? 4 : clef == Clef::Alto ? 3 : 2);
        if (clef == Clef::Treble8Below)
            add(node, "clef-octave-change", -1);
    }

    xml_node direction(xml_node measure, const char* placement)
    {
        xml_node node = add(measure, "direction");
        node.append_attribute("placement") = placement;
        return node;
    }

    void writeTempo(xml_node measure, int bar)
    {
        if (const std::string mark = m_score.rehearsalMark(bar); !mark.empty())
            add(add(direction(measure, "above"), "direction-type"), "rehearsal", mark);
        const BarInfo& info = m_score.barInfo[size_t(bar)];
        if (!info.text.empty()) {
            xml_node node = direction(measure, "above");
            node.append_attribute("system") = "only-top";
            add(add(node, "direction-type"), "words", info.text);
        }
        for (const auto& [sign, name] : {std::pair(Segno, "segno"), std::pair(Coda, "coda")}) {
            if (!(info.signs & sign))
                continue;
            xml_node node = direction(measure, "above");
            add(add(node, "direction-type"), name);
            add(node, "sound").append_attribute(name) = name;
        }
        if (info.tempo <= 0)
            return;
        xml_node node = direction(measure, "above");
        if (!info.tempoText.empty())
            add(add(node, "direction-type"), "words", info.tempoText);
        xml_node metronome = add(add(node, "direction-type"), "metronome");
        add(metronome, "beat-unit", "quarter");
        add(metronome, "per-minute", plain(info.tempo));
        add(node, "sound").append_attribute("tempo") = plain(info.tempo).c_str();
    }

    void writeSign(xml_node measure, int staff, int bar, const Sign& sign, Fraction now)
    {
        const int offset = ticks(sign.at - now);
        const Mark& mark = *sign.mark;
        if (mark.kind == Mark::Chord) {
            writeChord(measure, staff, bar, mark.text, offset);
            return;
        }
        const int octaves = mark.kind == Mark::Ottava ? octavesOf(mark.text) : 0;
        xml_node node = direction(measure, mark.kind == Mark::Text || octaves > 0 ? "above" : "below");
        xml_node type = add(node, "direction-type");
        if (mark.kind == Mark::Text) {
            add(type, "words", mark.text);
        } else if (mark.kind == Mark::Ottava) {
            // The type says where the notes stand, seen from where they sound.
            xml_node shift = add(type, "octave-shift");
            shift.append_attribute("type") = sign.end ? "stop" : octaves > 0 ? "down" : "up";
            shift.append_attribute("number") = sign.number;
            shift.append_attribute("size") = std::abs(octaves) == 2 ? 15 : 8;
        } else if (mark.kind == Mark::Pedal) {
            xml_node pedal = add(type, "pedal");
            pedal.append_attribute("type") = sign.end ? "stop" : "start";
            pedal.append_attribute("number") = sign.number;
            pedal.append_attribute("line") = "no";
            pedal.append_attribute("sign") = "yes";
        } else if (mark.isHairpin()) {
            xml_node wedge = add(type, "wedge");
            wedge.append_attribute("type") = sign.end ? "stop" : mark.kind == Mark::Crescendo ? "crescendo" : "diminuendo";
            wedge.append_attribute("number") = sign.number;
        } else {
            const bool known = mark.text == "sfz" || std::ranges::find(dynamicLevels(), mark.text) != dynamicLevels().end();
            if (known)
                add(add(type, "dynamics"), mark.text.c_str());
            else
                add(add(type, "dynamics"), "other-dynamics", mark.text);
        }
        if (offset != 0)
            add(node, "offset", offset);
        if (m_number > 0)
            add(node, "staff", m_number);
    }

    static size_t writeNoteName(xml_node node, const std::string& text, const char* step, const char* alter)
    {
        add(node, step, text.substr(0, 1));
        size_t n = 1;
        while (n < text.size() && n < 3 && (text[n] == '#' || text[n] == 'b'))
            ++n;
        if (n > 1)
            add(node, alter, text[1] == '#' ? int(n) - 1 : 1 - int(n));
        return n;
    }

    void writeChord(xml_node measure, int staff, int bar, const std::string& sounding, int offset)
    {
        const Pitch middleC{0, 0, 4};
        const Pitch written = m_score.written(staff, bar, middleC);
        const std::string chord = transposeChord(sounding, written.diatonic() - middleC.diatonic(), written.midi() - middleC.midi());
        xml_node node = add(measure, "harmony");
        if (chord[0] < 'A' || chord[0] > 'G') {
            add(add(node, "root"), "root-step", "C");
            xml_node kind = add(node, "kind");
            kind.append_attribute("text") = chord.c_str();
            kind.text().set("none");
        } else {
            const size_t slash = chord.rfind('/');
            const bool hasBass = slash != std::string::npos && slash + 1 < chord.size() && chord[slash + 1] >= 'A' && chord[slash + 1] <= 'G';
            const std::string upper = hasBass ? chord.substr(0, slash) : chord;
            const size_t name = writeNoteName(add(node, "root"), upper, "root-step", "root-alter");
            const std::string rest = upper.substr(name);
            const auto known = std::ranges::find_if(chordKinds, [&](const auto& k) { return rest == k.first; });
            xml_node kind = add(node, "kind");
            if (!rest.empty())
                kind.append_attribute("text") = rest.c_str();
            kind.text().set(known == std::end(chordKinds) ? "other" : known->second);
            if (hasBass)
                writeNoteName(add(node, "bass"), chord.substr(slash + 1), "bass-step", "bass-alter");
        }
        if (offset != 0)
            add(node, "offset", offset);
        if (m_number > 0)
            add(node, "staff", m_number);
    }

    void writeVoice(xml_node measure, int staff, int bar, const std::vector<Event>& events, const std::vector<Sign>& signs)
    {
        const Fraction length = m_score.barInfo[size_t(bar)].length();
        size_t sign = 0;
        const auto signsBefore = [&](Fraction end, Fraction now) {
            for (; sign < signs.size() && signs[sign].at < end; ++sign)
                writeSign(measure, staff, bar, signs[sign], now);
        };
        // Of the staff, so once for all its voices.
        const std::vector<ClefChange> none;
        const std::vector<ClefChange>& clefs = m_voice % 4 == 0 ? m_score.bar(staff, bar).clefs : none;
        size_t clef = 0;
        const auto clefsBefore = [&](Fraction end, Fraction now) {
            for (; clef < clefs.size() && clefs[clef].at < end; ++clef) {
                if (bar == 0 && clefs[clef].at == Fraction(0))
                    continue; // it is the first one already
                const int wait = ticks(clefs[clef].at - now);
                if (wait > 0)
                    add(add(measure, "forward"), "duration", wait);
                writeClef(add(measure, "attributes"), clefs[clef].clef, m_number);
                if (wait > 0)
                    add(add(measure, "backup"), "duration", wait);
            }
        };
        if (events.empty()) {
            signsBefore(length, 0);
            clefsBefore(length, 0);
            xml_node note = add(measure, "note");
            add(note, "rest").append_attribute("measure") = "yes";
            add(note, "duration", ticks(length));
            add(note, "voice", m_voice + 1);
            if (m_number > 0)
                add(note, "staff", m_number);
        }
        const std::vector<std::vector<const char*>> beams = beamsOf(events, m_score.barInfo[size_t(bar)]);
        Fraction now;
        for (size_t i = 0; i < events.size(); ++i) {
            signsBefore(now + events[i].length(), now);
            clefsBefore(now + events[i].length(), now);
            const bool tripletStarts = events[i].triplet && (i == 0 || events[i - 1].triplet != events[i].triplet);
            const bool tripletEnds = events[i].triplet && (i + 1 == events.size() || events[i + 1].triplet != events[i].triplet);
            writeEvent(measure, staff, bar, events, i, now, beams[i], tripletStarts, tripletEnds);
            now += events[i].length();
        }
        signsBefore(length + Fraction(1), length);
    }

    // The event before one, if it is in the same bar or the bar before.
    const Event* eventBefore(int staff, int bar, const std::vector<Event>& events, size_t index) const
    {
        const size_t voice = size_t(m_voice % 4);
        if (index > 0)
            return &events[index - 1];
        if (bar > 0 && voice < m_score.bar(staff, bar - 1).voices.size() && !m_score.bar(staff, bar - 1).voices[voice].events.empty())
            return &m_score.bar(staff, bar - 1).voices[voice].events.back();
        return nullptr;
    }

    // The pitches that are tied into an event.
    static std::vector<Pitch> tiedInto(const Event* before)
    {
        std::vector<Pitch> out;
        for (size_t i = 0; before && i < before->notes.size(); ++i) {
            if (before->notes[i].tiedToNext)
                out.push_back(before->notes[i].pitch());
        }
        return out;
    }

    void writePitch(xml_node node, int staff, int bar, const Note& note)
    {
        const Pitch pitch = m_score.written(staff, bar, note.pitch());
        xml_node p = add(node, "pitch");
        add(p, "step", std::string(1, "CDEFGAB"[pitch.step]));
        if (pitch.alter != 0)
            add(p, "alter", pitch.alter);
        add(p, "octave", pitch.octave - m_octave);
    }

    void writeGraces(xml_node measure, int staff, int bar, const std::vector<Grace>& graces)
    {
        int beams = graces.size() > 1 ? 9 : 0;
        for (const Grace& grace : graces)
            beams = std::min(beams, std::max(0, int(grace.value) - int(NoteValue::Quarter)));
        for (size_t i = 0; i < graces.size(); ++i) {
            for (const Note& note : graces[i].notes) {
                const bool isFirst = &note == &graces[i].notes.front();
                xml_node node = add(measure, "note");
                xml_node grace = add(node, "grace");
                if (graces[i].slash)
                    grace.append_attribute("slash") = "yes";
                if (!isFirst)
                    add(node, "chord");
                writePitch(node, staff, bar, note);
                add(node, "voice", m_voice + 1);
                add(node, "type", valueNames[int(graces[i].value)]);
                if (m_number > 0)
                    add(node, "staff", m_number);
                for (int level = 0; isFirst && level < beams; ++level) {
                    xml_node beam = add(node, "beam");
                    beam.append_attribute("number") = level + 1;
                    beam.text().set(i == 0 ? "begin" : i + 1 == graces.size() ? "end" : "continue");
                }
            }
        }
    }

    void writeEvent(xml_node measure, int staff, int bar, const std::vector<Event>& events, size_t index, Fraction now,
                    const std::vector<const char*>& beams, bool tripletStarts, bool tripletEnds)
    {
        const Event& event = events[index];
        const Event* before = eventBefore(staff, bar, events, index);
        const std::vector<Pitch> tied = tiedInto(before);
        const bool slideEnds = before && before->articulations & Glissando;
        writeGraces(measure, staff, bar, event.graces);
        for (size_t n = 0; n < std::max<size_t>(1, event.notes.size()); ++n) {
            xml_node node = add(measure, "note");
            const Note* note = event.isRest() ? nullptr : &event.notes[n];
            const bool isFirst = n == 0;
            if (!isFirst)
                add(node, "chord");
            bool tieEnds = false;
            if (note) {
                writePitch(node, staff, bar, *note);
                tieEnds = std::ranges::find(tied, note->pitch()) != tied.end();
            } else {
                add(node, "rest");
            }
            add(node, "duration", ticks(now + event.length()) - ticks(now));
            if (tieEnds)
                add(node, "tie").append_attribute("type") = "stop";
            if (note && note->tiedToNext)
                add(node, "tie").append_attribute("type") = "start";
            add(node, "voice", m_voice + 1);
            add(node, "type", valueNames[int(event.duration.value)]);
            for (int i = 0; i < event.duration.dots; ++i)
                add(node, "dot");
            if (event.triplet) {
                xml_node change = add(node, "time-modification");
                add(change, "actual-notes", event.tupletNotes);
                add(change, "normal-notes", normalCount(event.tupletNotes));
            }
            if (m_number > 0)
                add(node, "staff", m_number);
            for (size_t level = 0; isFirst && level < beams.size(); ++level) {
                xml_node beam = add(node, "beam");
                beam.append_attribute("number") = int(level) + 1;
                beam.text().set(beams[level]);
            }
            writeNotations(node, event, n, tieEnds, tripletStarts, tripletEnds, slideEnds);
            if (isFirst)
                writeLyrics(node, event);
        }
    }

    void writeNotations(xml_node node, const Event& event, size_t n, bool tieEnds, bool tripletStarts, bool tripletEnds, bool slideEnds)
    {
        const Note* note = event.isRest() ? nullptr : &event.notes[n];
        const bool isFirst = n == 0;
        xml_node all = node.append_child("notations");
        const auto typed = [&](const char* name, const char* type, int number) {
            xml_node out = add(all, name);
            out.append_attribute("type") = type;
            if (number > 0)
                out.append_attribute("number") = number;
        };
        if (tieEnds)
            typed("tied", "stop", 0);
        if (note && note->tiedToNext)
            typed("tied", "start", 0);
        if (isFirst) {
            if (event.slurEnd)
                typed("slur", "stop", m_voice + 1);
            if (event.slurStart)
                typed("slur", "start", m_voice + 1);
            if (tripletStarts)
                typed("tuplet", "start", 0);
            if (tripletEnds)
                typed("tuplet", "stop", 0);
            if (note && slideEnds)
                typed("glissando", "stop", m_voice + 1);
            if (event.articulations & Glissando)
                typed("glissando", "start", m_voice + 1);
            if (event.articulations & (Staccato | Tenuto | Accent | Marcato | breaths)) {
                xml_node list = add(all, "articulations");
                if (event.articulations & Accent)
                    add(list, "accent");
                if (event.articulations & Marcato)
                    add(list, "strong-accent");
                if (event.articulations & Staccato)
                    add(list, "staccato");
                if (event.articulations & Tenuto)
                    add(list, "tenuto");
                if (event.articulations & BreathMark)
                    add(list, "breath-mark");
                if (event.articulations & Caesura)
                    add(list, "caesura");
            }
            for (const auto& [ornament, name] : ornamentNames) {
                if (!(event.articulations & ornament))
                    continue;
                xml_node list = add(all, "ornaments");
                add(list, name);
                for (const auto& [alter, side] : {std::pair(event.ornamentAbove, "above"), {event.ornamentBelow, "below"}}) {
                    if (!alter)
                        continue;
                    xml_node accidental = add(list, "accidental-mark");
                    accidental.append_attribute("placement") = side;
                    accidental.text().set(*alter > 0 ? "sharp" : *alter < 0 ? "flat" : "natural");
                }
            }
            if (event.articulations & tremolos) {
                xml_node tremolo = add(add(all, "ornaments"), "tremolo");
                tremolo.append_attribute("type") = "single";
                tremolo.text().set(event.articulations & Tremolo1 ? 1 : event.articulations & Tremolo2 ? 2 : 3);
            }
            if (event.articulations & Fermata)
                add(all, "fermata");
        }
        writeTechnical(all, event, n);
        if (event.articulations & arpeggios) {
            xml_node arpeggio = add(all, "arpeggiate");
            if (!(event.articulations & Arpeggio))
                arpeggio.append_attribute("direction") = event.articulations & ArpeggioUp ? "up" : "down";
        }
        if (!all.first_child())
            node.remove_child(all);
    }

    // Playing techniques, and the fingers of a chord each at its own note.
    static void writeTechnical(xml_node all, const Event& event, size_t n)
    {
        xml_node list = all.append_child("technical");
        for (const auto& [sign, name] : technicalNames) {
            if (n == 0 && event.articulations & sign)
                add(list, name);
        }
        std::stringstream fingers(event.fingering);
        size_t finger = 0;
        for (std::string text; std::getline(fingers, text, '+'); ++finger) {
            if (!event.isRest() && std::min(finger, event.notes.size() - 1) == n)
                add(list, std::string("pima").find(text) != std::string::npos ? "pluck" : "fingering", text);
        }
        if (!list.first_child())
            all.remove_child(list);
    }

    void writeLyrics(xml_node node, const Event& event)
    {
        for (int verse = 0; verse < event.verseCount(); ++verse) {
            const std::string text = event.lyricOf(verse);
            if (text.empty())
                continue;
            xml_node lyric = add(node, "lyric");
            lyric.append_attribute("number") = verse + 1;
            if (text == "_") {
                add(lyric, "extend").append_attribute("type") = "continue";
                continue;
            }
            bool& sung = m_sung[{m_voice, verse}];
            const bool inWord = sung;
            const bool goesOn = text.size() > 1 && text.back() == '-';
            sung = goesOn;
            add(lyric, "syllabic", inWord ? (goesOn ? "middle" : "end") : (goesOn ? "begin" : "single"));
            add(lyric, "text", goesOn ? text.substr(0, text.size() - 1) : text);
        }
    }

    // For each note, what each of its beams does there.
    static std::vector<std::vector<const char*>> beamsOf(const std::vector<Event>& events, const BarInfo& info)
    {
        std::vector<std::vector<const char*>> out(events.size());
        const std::vector<Fraction> beats = info.beatStarts();
        std::vector<int> flags;
        std::vector<int64_t> beat;
        Fraction now;
        for (const Event& event : events) {
            flags.push_back(event.isRest() ? 0 : std::max(0, int(event.duration.value) - int(NoteValue::Quarter)));
            beat.push_back(std::ranges::upper_bound(beats, now) - beats.begin());
            now += event.length();
        }
        const auto joined = [&](size_t a, size_t b, int level) { return beat[a] == beat[b] && flags[a] > level && flags[b] > level; };
        for (size_t i = 0; i < events.size(); ++i) {
            const bool inBeam = (i > 0 && joined(i - 1, i, 0)) || (i + 1 < events.size() && joined(i, i + 1, 0));
            for (int level = 0; inBeam && level < flags[i]; ++level) {
                const bool before = i > 0 && joined(i - 1, i, level);
                const bool after = i + 1 < events.size() && joined(i, i + 1, level);
                const bool firstOfBeam = i == 0 || !joined(i - 1, i, 0);
                out[i].push_back(before && after ? "continue" : before ? "end" : after ? "begin" : firstOfBeam ? "forward hook" : "backward hook");
            }
        }
        return out;
    }

    Score m_score;
    pugi::xml_document m_xml;
    int m_number = 0; // of the staff in its part, or 0 if it is the only one
    int m_voice = 0;  // in its part, from 0
    int m_octave = 0; // 1 if the clef of the part has an 8 below it
    std::map<std::pair<int, int>, bool> m_sung; // whether the last syllable of a voice and verse goes on
};

} // namespace

std::string writeMusicXml(const Score& score)
{
    return Writer(score).write();
}

} // namespace toccata
