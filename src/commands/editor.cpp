#include "commands/editor.h"

#include "model/notation.h"
#include "model/repeats.h"

namespace toccata {

Editor::Editor(Score score, Transport* transport, FileActions* files, WindowActions* window) : transport(transport), files(files), window(window)
{
    doc.score = std::move(score);
}

void Editor::open(Score score)
{
    if (transport)
        transport->stop();
    doc = {};
    doc.score = std::move(score);
    mode = Mode::Edit;
    inputAccidental.reset();
    inputTriplet = false;
    anchor.reset();
    m_undo.clear();
    m_redo.clear();
}

void Editor::swap(Session& kept)
{
    if (transport)
        transport->stop();
    std::swap(doc, kept.doc);
    std::swap(mode, kept.mode);
    std::swap(anchor, kept.anchor);
    m_undo.swap(kept.undo);
    m_redo.swap(kept.redo);
    inputAccidental.reset();
    inputTriplet = false;
}

Moment Editor::currentMoment() const
{
    return mode == Mode::Write && doc.lastEntered ? *doc.lastEntered : doc.cursor;
}

const Event* Editor::currentEvent() const
{
    return eventAt(score(), doc.staff, doc.voice, currentMoment());
}

void Editor::pushUndo(Document before)
{
    m_undo.push_back(std::move(before));
    m_redo.clear();
}

bool Editor::undo()
{
    if (m_undo.empty())
        return false;
    m_redo.push_back(std::move(doc));
    doc = std::move(m_undo.back());
    m_undo.pop_back();
    return true;
}

bool Editor::redo()
{
    if (m_redo.empty())
        return false;
    m_undo.push_back(std::move(doc));
    doc = std::move(m_redo.back());
    m_redo.pop_back();
    return true;
}

std::string Editor::describePosition() const
{
    static const char* const names[] = {"whole", "half", "quarter", "eighth", "16th", "32nd", "64th"};
    const Moment at = currentMoment();
    std::string out = score().staffName(doc.staff);
    if (at.bar >= score().barCount())
        return out + ", end of score";
    if (doc.mark)
        return describeMark(score(), *doc.mark) + ", " + describeLift(liftOf(score(), *doc.mark)) + ", " + out + ", " + score().barName(doc.mark->at.bar);
    out += ", " + score().barName(at.bar);
    if (const std::string mark = score().rehearsalMark(at.bar); !mark.empty())
        out += " at mark " + mark;
    if (doc.voice > 0 || score().bar(doc.staff, at.bar).voices.size() > 1)
        out += ", voice " + std::to_string(doc.voice + 1);
    std::string extra;
    for (const Mark& mark : score().bar(doc.staff, at.bar).marks) {
        if (mark.at != at.offset)
            continue;
        extra += mark.kind == Mark::Chord ? ", chord symbol " + mark.text
            : mark.kind == Mark::Dynamic  ? ", " + mark.text
            : mark.kind == Mark::Crescendo ? ", crescendo"
                                           : ", diminuendo";
    }
    static const std::map<Clef, const char*> clefs = {
        {Clef::Treble, "treble"}, {Clef::Treble8Below, "treble"}, {Clef::Alto, "alto"}, {Clef::Tenor, "tenor"}, {Clef::Bass, "bass"}};
    if (const Clef clef = score().clefAt(doc.staff, at); clef != score().clefBefore(doc.staff, at))
        extra += std::string(", change to ") + clefs.at(clef) + " clef";
    if (const BarInfo& info = score().barInfo[at.bar]; at.offset == Fraction(0)) {
        extra += info.repeatStart ? ", start of repeat" : "";
        extra += info.endings ? ", ending " + endingsText(info.endings) : "";
        for (Sign sign : {Segno, Coda, ToCoda, Fine}) {
            if (info.signs & sign)
                extra += ", " + signText(sign) + (sign == ToCoda || sign == Fine ? " after this bar" : "");
        }
        extra += info.repeatEnd ? ", end of repeat after this bar" : "";
        extra += info.repeatEnd > 2 ? " (" + std::to_string(info.repeatEnd) + " times)" : "";
        extra += info.jump != Jump::None ? ", " + jumpText(info.jump) + " after this bar" : "";
    }
    const Event* event = currentEvent();
    if (!event)
        return out + ", empty bar" + extra;
    out += ",";
    const Instrument& instrument = score().staves[doc.staff]->instrument;
    std::string warning;
    for (const Note& note : event->notes) {
        out += " " + score().written(doc.staff, at.bar, note.pitch()).name();
        if (!instrument.canPlay(note.pitch()))
            warning = std::string(", too ") + (note.pitch().midi() < instrument.lowestMidi ? "low" : "high") + " for " + instrument.name;
    }
    if (event->duration.dots)
        out += event->duration.dots > 1 ? " double-dotted" : " dotted";
    out += std::string(" ") + names[int(event->duration.value)];
    out += event->isRest() ? " rest" : event->notes.size() > 1 ? " chord" : " note";
    if (event->triplet)
        out += " in a triplet";
    static const std::pair<Articulation, const char*> articulations[] = {
        {Staccato, ", staccato"}, {Tenuto, ", tenuto"}, {Accent, ", accent"}, {Marcato, ", marcato"}, {Fermata, ", fermata"},
        {Trill, ", trill"}, {Turn, ", turn"}, {InvertedTurn, ", inverted turn"}, {Mordent, ", mordent"}, {ShortTrill, ", short trill"}};
    for (const auto& [articulation, name] : articulations) {
        if (event->articulations & articulation)
            out += name;
    }
    if (!event->graces.empty())
        out += (event->graces.size() == 1 ? ", grace note " : ", grace notes ") + gracesAt(score(), doc.staff, doc.voice, at);
    if (event->slurEnd)
        out += ", end of slur";
    if (event->slurStart)
        out += ", start of slur";
    if (!event->lyric.empty() && event->lyric != "_")
        out += ", lyric " + event->lyric;
    return out + extra + warning;
}

} // namespace toccata
