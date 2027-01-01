// What the menu bar and the toolbars offer. Everything in them is an action that also has a place in
// the search and in the key settings, so they show the user's own keys.

#include "app/controller.h"
#include "platform/keys.h"

namespace toccata {
namespace {

struct Item {
    const char* label = nullptr;   // instead of the action's title; for a menu, its name
    const char* command = nullptr; // none for a line, or for a menu
    Args args = {};
    const char* writing = nullptr; // the command for the same thing in write mode
    std::vector<Item> items = {};
};

Item go(const char* command, Args args = {}, const char* label = nullptr) { return {label, command, std::move(args)}; }
Item both(const char* edit, const char* write, Args args = {}, const char* label = nullptr) { return {label, edit, std::move(args), write}; }
Item sub(const char* name, std::vector<Item> items) { return {name, nullptr, {}, nullptr, std::move(items)}; }
const Item line;

std::vector<Item> lengths()
{
    std::vector<Item> out;
    for (const auto& [value, name] : {std::pair("whole", "Whole"), {"half", "Half"}, {"quarter", "Quarter"}, {"eighth", "8th"},
                                      {"sixteenth", "16th"}, {"thirtysecond", "32nd"}})
        out.push_back(both("note.duration", "input.duration", {{"value", value}}, name));
    return out;
}

std::vector<Item> dynamics()
{
    std::vector<Item> out;
    for (const char* level : {"ppp", "pp", "p", "mp", "mf", "f", "ff", "fff", "sfz"})
        out.push_back(go("mark.dynamic", {{"text", level}}));
    return out;
}

std::vector<Item> signs(std::initializer_list<const char*> kinds, const char* command = "mark.articulation")
{
    std::vector<Item> out;
    for (const char* kind : kinds)
        out.push_back(kind ? go(command, {{"kind", kind}}) : line);
    return out;
}

std::vector<Item> ornamentItems()
{
    std::vector<Item> out = signs({"trill", "shortTrill", "mordent", "turn", "invertedTurn"}, "mark.ornament");
    for (const char* side : {"", "below"}) {
        out.push_back(line);
        for (const char* alter : {"1", "-1", "0"})
            out.push_back(go("ornament.accidental", *side ? Args{{"alter", alter}, {"side", side}} : Args{{"alter", alter}}));
    }
    return out;
}

std::vector<Item> clefs()
{
    return {go("clef.set", {{"clef", "treble"}}, "Treble"), go("clef.set", {{"clef", "bass"}}, "Bass"), go("clef.set", {{"clef", "alto"}}, "Alto"),
            go("clef.set", {{"clef", "tenor"}}, "Tenor"), line, go("clef.set", {{"clef", ""}})};
}

std::vector<Item> repeats()
{
    std::vector<Item> out = {go("repeat.start"), go("repeat.end"), go("repeat.around"), go("repeat.times"), line};
    for (const char* number : {"1", "2", "3"})
        out.push_back(go("ending.set", {{"text", number}}));
    out.insert(out.end(), {go("ending.ask"), line});
    for (const char* sign : {"segno", "coda", "toCoda", "fine"})
        out.push_back(go("sign.toggle", {{"sign", sign}}));
    out.push_back(line);
    for (const char* text : {"D.C.", "D.C. al Fine", "D.C. al Coda", "D.S.", "D.S. al Fine", "D.S. al Coda"})
        out.push_back(go("jump.toggle", {{"text", text}}));
    return out;
}

const std::vector<Item>& menuTree()
{
    static const std::vector<Item> tree = {
        sub("&File", {go("file.new"), go("file.open"), go("file.close"), line, go("file.save"), go("file.saveAs"), go("file.export"), line, go("file.print")}),
        sub("&Edit", {go("edit.undo"), go("edit.redo"), line, go("music.cut", {{"else", "note"}}), go("music.copy", {{"else", "note"}}),
                      go("music.paste"), go("music.delete", {{"else", "note"}}), line, go("select.all"), go("select.voice"), line,
                      go("music.repeat"), go("music.send"), go("music.transpose"), go("edit.again"), line, go("cursor.goto"), line, go("app.preferences")}),
        sub("&View", {go("view.zoom", {{"by", "1"}}), go("view.zoom", {{"by", "-1"}}), go("view.zoom", {{"by", "0"}}), line,
                      sub("Theme", {go("view.theme", {{"name", "light"}}, "Light"), go("view.theme", {{"name", "dark"}}, "Dark"),
                                    go("view.theme", {{"name", "system"}}, "Follow Windows"), line, go("view.paper", {}, "White score paper")}),
                      go("view.contrast", {}, "High contrast"), go("view.size", {{"by", "1"}}), go("view.size", {{"by", "-1"}}), line,
                      go("app.keypad", {}, "Keypad"), go("app.keypadMove"), go("view.concertPitch", {}, "Concert pitch"), line,
                      go("file.turn", {{"by", "1"}}), go("file.turn", {{"by", "-1"}})}),
        sub("&Add", {go("instrument.add"), go("bars.insert"), go("bars.append"), go("pickup.set"), line, go("key.set"), go("time.set"), sub("Clef", clefs()), go("tempo.set"),
                     go("rehearsal.toggle", {}, "Rehearsal mark"), sub("Repeats and endings", repeats()), line, sub("Dynamics", dynamics()),
                     go("mark.hairpin", {{"kind", "crescendo"}}), go("mark.hairpin", {{"kind", "diminuendo"}}),
                     sub("Articulations", {go("mark.articulation", {{"kind", "staccato"}}), go("mark.articulation", {{"kind", "tenuto"}}),
                                           go("mark.articulation", {{"kind", "accent"}}), go("mark.articulation", {{"kind", "marcato"}}),
                                           go("mark.articulation", {{"kind", "fermata"}})}),
                     sub("Ornaments", ornamentItems()),
                     sub("Lines", signs({"8va", "8vb", "15ma", "15mb", nullptr, "pedal"}, "mark.line")),
                     sub("Tremolo, arpeggio, glissando", signs({"tremolo1", "tremolo2", "tremolo3", nullptr, "arpeggio", "arpeggioUp", "arpeggioDown", nullptr, "glissando"})),
                     sub("Breaths and techniques", signs({"breath", "caesura", nullptr, "downBow", "upBow", "harmonic", "stopped", "snapPizzicato"})),
                     go("grace.set", {}, "Grace notes"), go("grace.slash", {}, "Slash through grace notes"), go("mark.slur", {}, "Slur"), line, go("lyrics.set"), go("lyrics.set", {{"verse", "2"}}), go("chords.set"), go("fingering.set"),
                     go("text.set"), go("text.all")}),
        sub("F&ormat", {sub("Note length", lengths()), both("note.dot", "input.dot", {}, "Dot"), both("note.triplet", "input.triplet", {}, "Triplet"), both("note.triplet", "input.triplet", {{"notes", "5"}}, "Quintuplet"),
                        both("note.tie", "note.enterTied", {}, "Tie"), both("note.makeRest", "note.rest", {}, "Rest"),
                        sub("Accidental", {both("note.accidental", "input.accidental", {{"alter", "-1"}}, "Flat"),
                                           both("note.accidental", "input.accidental", {{"alter", "0"}}, "Natural"),
                                           both("note.accidental", "input.accidental", {{"alter", "1"}}, "Sharp")}),
                        sub("Voice", {go("voice.set", {{"voice", "1"}}), go("voice.set", {{"voice", "2"}}), go("voice.set", {{"voice", "3"}}),
                                      go("voice.set", {{"voice", "4"}})}),
                        line, go("mark.dynamic", {{"text", ""}}), go("mark.clear", {}, "Remove all markings"),
                        go("mark.reset"), line, go("title.set"), go("composer.set"), line,
                        go("instrument.move", {{"by", "-1"}}), go("instrument.move", {{"by", "1"}}), go("instrument.remove"),
                        go("bars.remove", {{"else", "bar"}})}),
        sub("&Tools", {both("mode.write", "mode.edit"), line, go("play.toggle"), go("play.rewind"), line, go("range.next"), line,
                       go("app.palette"), go("app.keys")}),
        sub("&Help", {go("app.cheatSheet"), go("app.news")}),
    };
    return tree;
}

const std::vector<Item>& zoomItems()
{
    static const std::vector<Item> items = {go("view.zoom", {{"by", "1"}}), go("view.zoom", {{"by", "-1"}}), go("view.zoom", {{"by", "0"}})};
    return items;
}

// All items that do something, so that a number can stand for one.
void collect(const std::vector<Item>& items, std::vector<const Item*>& out)
{
    for (const Item& item : items) {
        if (item.command)
            out.push_back(&item);
        collect(item.items, out);
    }
}

const std::vector<const Item*>& places()
{
    static const std::vector<const Item*> all = [] {
        std::vector<const Item*> out;
        collect(menuTree(), out);
        collect(zoomItems(), out);
        return out;
    }();
    return all;
}

QVariantList forWindow(const std::vector<Item>& items)
{
    QVariantList out;
    for (const Item& item : items) {
        if (item.command)
            out.append(QVariantMap{{QStringLiteral("place"), int(std::ranges::find(places(), &item) - places().begin())}});
        else if (item.label)
            out.append(QVariantMap{{QStringLiteral("title"), QString::fromLatin1(item.label)}, {QStringLiteral("items"), forWindow(item.items)}});
        else
            out.append(QVariantMap());
    }
    return out;
}

} // namespace

QVariantList Controller::menus() const { return forWindow(menuTree()); }
QVariantList Controller::zoomMenu() const { return forWindow(zoomItems()); }

QVariantMap Controller::describe(const std::string& command, const Args& args) const
{
    const std::string mode = writing() ? "write" : "edit";
    int action = findAction(mode, command, args);
    if (action < 0)
        action = findAction("any", command, args);
    const bool here = action >= 0;
    if (!here)
        action = findAction(writing() ? "edit" : "write", command, args);
    Q_ASSERT(action >= 0);

    QString reason;
    if (!here)
        reason = writing() ? tr("Works in edit mode") : tr("Works in write mode");
    else if (command == "edit.undo" && !m_editor.canUndo())
        reason = tr("Nothing to undo");
    else if (command == "edit.redo" && !m_editor.canRedo())
        reason = tr("Nothing to redo");
    else if (command == "view.paper" && (m_view.highContrast() || !m_view.dark()))
        reason = tr("For the dark theme");
    else if (const Command* c = m_commands.find(command); c->unavailable)
        reason = QString::fromStdString(c->unavailable(m_editor));
    return {{QStringLiteral("action"), action},
            {QStringLiteral("title"), QString::fromStdString(allActions()[size_t(action)].title)},
            {QStringLiteral("keys"), here ? keyFor(command, args) : QString()},
            {QStringLiteral("reason"), reason}};
}

QVariantMap Controller::menuItem(int place) const
{
    if (place < 0 || place >= int(places().size()))
        return {};
    const Item& item = *places()[size_t(place)];
    const std::string command = writing() && item.writing ? item.writing : item.command;
    QVariantMap out = describe(command, item.args);
    if (item.label)
        out[QStringLiteral("title")] = QString::fromLatin1(item.label);
    std::optional<bool> checked;
    if (command == "view.theme")
        checked = item.args.text("name") == (m_view.theme() == Appearance::Light ? "light" : m_view.theme() == Appearance::Dark ? "dark" : "system");
    else if (command == "view.paper")
        checked = !m_view.darkPaper();
    else if (command == "view.contrast")
        checked = m_view.highContrast();
    else if (command == "app.keypad")
        checked = m_view.keypad();
    else if (command == "view.concertPitch")
        checked = m_editor.score().concertPitch;
    else if (command == "voice.set")
        checked = item.args.number("voice") == m_editor.doc.voice + 1;
    else if (item.writing && command != "mode.edit" && command != "mode.write")
        checked = faceOf(allActions()[size_t(out[QStringLiteral("action")].toInt())]).on;
    out[QStringLiteral("checkable")] = checked.has_value();
    out[QStringLiteral("checked")] = checked.value_or(false);
    return out;
}

QVariantMap Controller::bar() const
{
    QVariantMap out;
    for (const char* command : {"file.new", "file.open", "file.save", "edit.undo", "edit.redo", "play.rewind", "play.toggle", "tempo.set",
                                "app.palette", "app.keypad", "app.cheatSheet", "select.start", "music.copy", "music.paste", "music.delete",
                                "music.repeat", "edit.again", "music.send", "music.transpose", "cursor.goto", "key.set", "time.set", "lyrics.set"})
        out[QString::fromLatin1(command).replace(u'.', u'_')] = describe(command);
    // The switch between the modes. The mode you are in has no action.
    out[QStringLiteral("mode")] = describe(writing() ? "mode.edit" : "mode.write");
    const int last = m_editor.score().barCount() - 1;
    out[QStringLiteral("tempo")] = QString::number(std::lround(m_editor.score().tempoAt(std::min(m_editor.currentMoment().bar, last))));
    out[QStringLiteral("zoom")] = tr("%1%").arg(std::lround(m_view.zoom() * 100));
    return out;
}

QVariantList Controller::noteBar() const
{
    struct Button {
        const char* edit;
        const char* write;
        Args args;
        const char* text = "";
        bool line = false;
    };
    static const Button buttons[] = {
        {"note.duration", "input.duration", {{"value", "thirtysecond"}}, "", true}, {"note.duration", "input.duration", {{"value", "sixteenth"}}},
        {"note.duration", "input.duration", {{"value", "eighth"}}}, {"note.duration", "input.duration", {{"value", "quarter"}}},
        {"note.duration", "input.duration", {{"value", "half"}}}, {"note.duration", "input.duration", {{"value", "whole"}}},
        {"note.dot", "input.dot", {}}, {"note.tie", "note.enterTied", {}}, {"note.triplet", "input.triplet", {}, "3"}, {"note.makeRest", "note.rest", {}},
        {"note.accidental", "input.accidental", {{"alter", "-1"}}, "", true}, {"note.accidental", "input.accidental", {{"alter", "0"}}},
        {"note.accidental", "input.accidental", {{"alter", "1"}}}};
    QVariantList out;
    for (const Button& button : buttons) {
        QVariantMap entry = describe(writing() ? button.write : button.edit, button.args);
        const Face face = faceOf(allActions()[size_t(entry[QStringLiteral("action")].toInt())]);
        entry[QStringLiteral("symbol")] = *button.text ? 0 : face.symbol;
        entry[QStringLiteral("on")] = face.on;
        entry[QStringLiteral("text")] = QString::fromLatin1(button.text);
        entry[QStringLiteral("line")] = button.line;
        out.append(entry);
    }
    return out;
}

QVariantList Controller::groupBar() const
{
    QVariantList out;
    const KeyMap& keymap = m_input.keymap();
    for (const auto& [start, label] : keymap.sequences()) {
        // Only groups that work in both modes. The key for note lengths is on the note buttons.
        const auto binding = std::ranges::find_if(keymap.all(), [&](const Binding& b) { return b.what().mode == "any" && b.keys.starts_with(start + " "); });
        if (binding == keymap.all().end())
            continue;
        const auto has = [&](const char* command) {
            return std::ranges::any_of(keymap.all(), [&](const Binding& b) { return b.keys.starts_with(start + " ") && b.what().command == command; });
        };
        const int symbol = has("mark.line") ? 0xE511 : has("mark.dynamic") ? 0xE52D : 0; // 8va, mf
        out.append(QVariantMap{{QStringLiteral("key"), QString::fromStdString(start)},
                               {QStringLiteral("keys"), QString::fromStdString(keysForDisplay(start))},
                               {QStringLiteral("title"), QString::fromStdString(label)},
                               {QStringLiteral("symbol"), symbol},
                               {QStringLiteral("icon"), symbol ? QString() : QStringLiteral("repeats")}});
    }
    return out;
}

QVariantList Controller::startKeys() const
{
    QVariantList out;
    for (const char* command : {"app.palette", "app.keys", "app.preferences"}) {
        if (const QVariantMap entry = describe(command); !entry[QStringLiteral("keys")].toString().isEmpty())
            out.append(entry);
    }
    return out;
}

Controller::Face Controller::faceOf(const toccata::Action& action) const
{
    static const std::map<std::string, std::pair<int, NoteValue>> values = {
        {"whole", {0xE1D2, NoteValue::Whole}},         {"half", {0xE1D3, NoteValue::Half}},
        {"quarter", {0xE1D5, NoteValue::Quarter}},     {"eighth", {0xE1D7, NoteValue::Eighth}},
        {"sixteenth", {0xE1D9, NoteValue::Sixteenth}}, {"thirtysecond", {0xE1DB, NoteValue::ThirtySecond}}};
    const Event* event = writing() ? nullptr : m_editor.currentEvent();
    const Note* note = event && !event->isRest() ? &event->notes.front() : nullptr;
    const std::string& c = action.command;
    if (c == "input.duration" || c == "note.duration") {
        const auto& [glyph, value] = values.at(action.args.text("value"));
        return {glyph, writing() ? m_editor.inputDuration.value == value : event && event->duration.value == value};
    }
    if (c == "input.accidental" || c == "note.accidental") {
        const int alter = *action.args.number("alter");
        return {alter < 0 ? 0xE260 : alter > 0 ? 0xE262 : 0xE261,
                writing() ? m_editor.inputAccidental == alter : note && alter != 0 && note->pitch().alter == alter};
    }
    if (c == "input.dot" || c == "note.dot")
        return {0xE1E7, writing() ? m_editor.inputDuration.dots > 0 : event && event->duration.dots > 0};
    if (c == "note.rest" || c == "note.makeRest")
        return {0xE4E5, event && event->isRest()};
    if (c == "note.tie")
        return {0, note && note->tiedToNext};
    if (c == "input.triplet")
        return {0, m_editor.inputTuplet == action.args.number("notes").value_or(3)};
    if (c == "note.triplet")
        return {0, event && event->triplet && event->tupletNotes == action.args.number("notes").value_or(3)};
    return {};
}

} // namespace toccata
