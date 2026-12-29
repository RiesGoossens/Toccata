#include "commands/editor.h"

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
    anchor.reset();
    m_undo.clear();
    m_redo.clear();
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
    out += ", bar " + std::to_string(at.bar + 1);
    const Event* event = currentEvent();
    if (!event)
        return out + ", empty bar";
    out += ",";
    for (const Note& note : event->notes)
        out += " " + score().staves[doc.staff]->instrument.written(note.pitch()).name();
    if (event->duration.dots)
        out += event->duration.dots > 1 ? " double-dotted" : " dotted";
    out += std::string(" ") + names[int(event->duration.value)];
    return out + (event->isRest() ? " rest" : event->notes.size() > 1 ? " chord" : " note");
}

} // namespace toccata
