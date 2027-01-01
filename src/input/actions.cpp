#include "input/actions.h"

#include "model/notation.h"

#include <algorithm>
#include <sstream>

namespace toccata {
namespace {

std::string lower(std::string s)
{
    for (char& c : s) {
        if (c >= 'A' && c <= 'Z')
            c += 'a' - 'A';
    }
    return s;
}

std::vector<Action> makeActions()
{
    std::vector<Action> out;
    const auto add = [&](std::string mode, std::string command, Args args, std::string title, std::string hint = "",
                         std::string words = "") {
        out.push_back({std::move(mode), std::move(command), std::move(args), std::move(title), std::move(hint), std::move(words)});
    };
    struct Value {
        const char *id, *title, *hint, *words;
    };
    static const Value values[] = {{"thirtysecond", "32nd note", "32nd", "demisemiquaver thirty-second"},
                                   {"sixteenth", "16th note", "16th", "semiquaver sixteenth"},
                                   {"eighth", "8th note", "8th", "quaver eighth"},
                                   {"quarter", "Quarter note", "Quarter", "crotchet 4th"},
                                   {"half", "Half note", "Half", "minim 2nd"},
                                   {"whole", "Whole note", "Whole", "semibreve"}};
    static const Value accidentals[] = {{"-1", "Flat", "Flat", "accidental"},
                                        {"1", "Sharp", "Sharp", "accidental"},
                                        {"0", "Natural", "Natural", "accidental"}};
    const std::string steps = "ABCDEFG";

    // Write mode
    for (char step : steps)
        add("write", "note.enter", {{"step", {step}}}, std::string("Write the note ") + step, "Note", "enter");
    for (const Value& v : values)
        add("write", "input.duration", {{"value", v.id}}, v.title, v.hint, v.words + std::string(" length duration"));
    add("write", "note.rest", {}, "Write a rest", "Rest", "enter silence");
    add("write", "input.dot", {}, "Dot the next note", "Dot", "dotted");
    add("write", "input.triplet", {}, "Triplets on or off for the next notes", "Triplet", "tuplet three");
    add("write", "input.triplet", {{"notes", "5"}}, "Quintuplets on or off for the next notes", "Quintuplet", "tuplet five 5 in the time of 4");
    add("write", "note.slur", {}, "Start or end a slur", "Slur", "legato phrase");
    add("write", "note.enterTied", {}, "Same note again, tied", "Tie");
    for (const Value& a : accidentals)
        add("write", "input.accidental", {{"alter", a.id}}, a.title + std::string(" for the next note"), a.hint, a.words);
    for (char step : steps)
        add("write", "note.chord", {{"step", {step}}}, std::string("Add ") + step + " to the chord", step == 'A' ? "Add to chord" : "");
    add("write", "cursor.note", {{"by", "-1"}}, "Previous note", "", "left back");
    add("write", "cursor.note", {{"by", "1"}}, "Next note", "", "right forward");
    add("write", "note.move", {{"steps", "-7"}}, "Octave down", "Octave down", "lower");
    add("write", "note.move", {{"steps", "7"}}, "Octave up", "Octave up", "higher");
    add("write", "mode.edit", {}, "Edit mode", "Edit mode", "stop writing");

    // Edit mode
    add("edit", "mode.write", {}, "Write mode", "Write", "note input enter notes");
    add("edit", "select.start", {}, "Select", "Select", "selection");
    add("edit", "music.copy", {}, "Copy", "Copy");
    add("edit", "music.paste", {}, "Paste", "Paste");
    add("edit", "music.delete", {}, "Delete", "Delete", "clear empty remove");
    add("edit", "music.repeat", {}, "Repeat music", "Repeat", "duplicate");
    add("edit", "edit.again", {}, "Repeat the last action", "Again");
    add("edit", "music.send", {}, "Send to another instrument", "Send", "copy arrange staff");
    add("edit", "music.transpose", {}, "Transpose by an interval or to a key", "Transpose", "octave signature");
    add("edit", "cursor.goto", {}, "Go to a bar, instrument or rehearsal mark", "Go to", "measure staff jump find");
    add("edit", "mark.next", {{"by", "1"}}, "Choose a marking, or the next one", "Marking", "select move dynamics lyrics chord symbols tempo snap");
    add("edit", "mark.next", {{"by", "-1"}}, "Choose the marking before", "", "select previous markings");
    add("edit", "mark.nudge", {{"by", "1"}}, "Move the marking up", "", "higher height markings");
    add("edit", "mark.nudge", {{"by", "-1"}}, "Move the marking down", "", "lower height markings");
    add("edit", "mark.shift", {{"by", "-1"}}, "Move the marking to the previous note", "", "left back markings");
    add("edit", "mark.shift", {{"by", "1"}}, "Move the marking to the next note", "", "right forward markings");
    add("edit", "mark.remove", {}, "Remove the marking", "", "delete chosen markings");
    add("edit", "cursor.note", {{"by", "-1"}}, "Previous note", "Note", "left back");
    add("edit", "cursor.note", {{"by", "1"}}, "Next note", "Note", "right forward");
    add("edit", "cursor.bar", {{"by", "-1"}}, "Previous bar", "Bar", "measure left back");
    add("edit", "cursor.bar", {{"by", "1"}}, "Next bar", "Bar", "measure right forward");
    add("edit", "cursor.staff", {{"by", "-1"}}, "Staff above", "Staff", "instrument up");
    add("edit", "cursor.staff", {{"by", "1"}}, "Staff below", "Staff", "instrument down");
    for (const Value& v : values)
        add("edit", "note.duration", {{"value", v.id}}, std::string("Change to ") + (v.title[0] == '8' ? "an " : "a ") + lower(v.title), v.hint, v.words + std::string(" length duration"));
    add("edit", "note.dot", {}, "Dot or undot the note", "Dot", "dotted");
    add("edit", "note.triplet", {}, "Make a triplet, or undo it", "Triplet", "tuplet three");
    add("edit", "note.triplet", {{"notes", "5"}}, "Quintuplet, or back to one note", "Quintuplet", "tuplet five 5 in the time of 4");
    add("edit", "note.tie", {}, "Tie to the next note", "Tie");
    for (const Value& a : accidentals)
        add("edit", "note.accidental", {{"alter", a.id}}, std::string("Make the note ") + char(a.title[0] + 32) + (a.title + 1), "", a.words);
    add("edit", "note.makeRest", {}, "Turn the note into a rest", "", "silence");
    add("edit", "mode.edit", {}, "Deselect", "", "nothing none");

    // Both modes
    add("any", "play.toggle", {}, "Play or stop", "Play / stop", "playback listen hear");
    add("any", "play.rewind", {}, "Go to the start", "", "rewind beginning first bar playback home");
    add("any", "app.palette", {}, "Search all commands", "All commands", "palette find");
    add("any", "edit.undo", {}, "Undo", "Undo");
    add("any", "edit.redo", {}, "Redo");
    add("any", "file.save", {}, "Save", "Save");
    add("any", "file.saveAs", {}, "Save as");
    add("any", "file.open", {}, "Open a score", "", "file import musicxml");
    add("any", "file.new", {}, "New score", "", "file create");
    add("any", "file.print", {}, "Print or save as PDF", "", "file export parts paper printer");
    add("any", "file.export", {}, "Export as MusicXML", "", "file save share musescore sibelius finale dorico");
    add("any", "title.set", {}, "Title", "", "name of the score heading rename");
    add("any", "composer.set", {}, "Composer", "", "author arranger heading name");
    add("any", "key.set", {}, "Key signature", "Key");
    add("any", "time.set", {}, "Time signature", "Time signature", "meter");
    // Markings
    for (size_t i = 0; i < dynamicLevels().size(); ++i) {
        static const char* const meanings[] = {"very very quiet", "very quiet", "quiet", "moderately quiet",
                                               "moderately loud", "loud", "very loud", "very very loud"};
        static const char* const names[] = {"pianississimo", "pianissimo", "piano", "mezzo-piano",
                                            "mezzo-forte", "forte", "fortissimo", "fortississimo"};
        add("any", "mark.dynamic", {{"text", dynamicLevels()[i]}}, "Dynamic " + dynamicLevels()[i] + ", " + meanings[i],
            dynamicLevels()[i], names[i] + std::string(" dynamics markings soft volume"));
    }
    add("any", "mark.dynamic", {{"text", "sfz"}}, "Dynamic sfz, sudden accent", "sfz", "sforzando dynamics markings");
    add("any", "mark.dynamic", {{"text", ""}}, "Remove the dynamic", "No dynamic", "markings");
    add("any", "mark.hairpin", {{"kind", "crescendo"}}, "Crescendo", "Crescendo", "hairpin louder dynamics markings");
    add("any", "mark.hairpin", {{"kind", "diminuendo"}}, "Diminuendo", "Diminuendo", "decrescendo hairpin softer quieter dynamics markings");
    add("any", "mark.articulation", {{"kind", "staccato"}}, "Staccato", "Staccato", "short dot articulation markings");
    add("any", "mark.articulation", {{"kind", "tenuto"}}, "Tenuto", "Tenuto", "long line articulation markings");
    add("any", "mark.articulation", {{"kind", "accent"}}, "Accent", "Accent", "articulation markings");
    add("any", "mark.articulation", {{"kind", "marcato"}}, "Marcato", "Marcato", "strong accent articulation markings");
    add("any", "mark.articulation", {{"kind", "fermata"}}, "Fermata", "Fermata", "pause hold articulation markings");
    for (const Value& v : {Value{"trill", "Trill", "Trill", ""}, {"turn", "Turn", "Turn", "gruppetto"}, {"invertedTurn", "Inverted turn", "Inverted turn", "gruppetto"},
                           {"mordent", "Mordent", "Mordent", "lower"}, {"shortTrill", "Short trill", "Short trill", "pralltriller inverted upper mordent"}})
        add("any", "mark.ornament", {{"kind", v.id}}, v.title, v.hint, v.words + std::string(" ornament markings"));
    for (const Value& v : {Value{"8va", "8va line, an octave higher", "8va", "ottava alta"}, {"8vb", "8vb line, an octave lower", "8vb", "ottava bassa"},
                           {"15ma", "15ma line, two octaves higher", "15ma", "quindicesima ottava"}, {"15mb", "15mb line, two octaves lower", "15mb", "quindicesima ottava"},
                           {"pedal", "Pedal", "Pedal", "ped sustain piano"}})
        add("any", "mark.line", {{"kind", v.id}}, v.title, v.hint, v.words + std::string(" line markings"));
    for (const Value& v : {Value{"tremolo1", "Tremolo, one stroke", "Tremolo 1", "repeat 8th eighth"}, {"tremolo2", "Tremolo, two strokes", "Tremolo 2", "repeat 16th sixteenth"},
                           {"tremolo3", "Tremolo, three strokes", "Tremolo 3", "repeat 32nd fast roll"}, {"arpeggio", "Arpeggio", "Arpeggio", "rolled broken chord strum"},
                           {"arpeggioUp", "Arpeggio upwards, with an arrow", "Arpeggio up", "rolled broken chord strum"}, {"arpeggioDown", "Arpeggio downwards, with an arrow", "Arpeggio down", "rolled broken chord strum"},
                           {"glissando", "Glissando to the next note", "Glissando", "slide gliss portamento"}, {"breath", "Breath mark", "Breath", "comma pause"}, {"caesura", "Caesura", "Caesura", "railroad tracks pause break"},
                           {"downBow", "Down bow", "Down bow", "strings violin playing technique"}, {"upBow", "Up bow", "Up bow", "strings violin playing technique"},
                           {"harmonic", "Harmonic", "Harmonic", "flageolet open string playing technique"}, {"stopped", "Stopped or muted, or left-hand pizzicato", "Stopped", "plus horn brass closed playing technique"},
                           {"snapPizzicato", "Snap pizzicato", "Snap pizz.", "bartok strings playing technique"}})
        add("any", "mark.articulation", {{"kind", v.id}}, v.title, v.hint, v.words + std::string(" markings"));
    add("any", "ornament.accidental", {{"alter", "1"}}, "Sharp on the ornament", "Ornament sharp", "accidental trill turn mordent markings");
    add("any", "ornament.accidental", {{"alter", "-1"}}, "Flat on the ornament", "Ornament flat", "accidental trill turn mordent markings");
    add("any", "ornament.accidental", {{"alter", "0"}}, "Natural on the ornament", "Ornament natural", "accidental trill turn mordent markings");
    add("any", "ornament.accidental", {{"alter", "1"}, {"side", "below"}}, "Sharp below the ornament", "", "accidental turn markings");
    add("any", "ornament.accidental", {{"alter", "-1"}, {"side", "below"}}, "Flat below the ornament", "", "accidental turn markings");
    add("any", "ornament.accidental", {{"alter", "0"}, {"side", "below"}}, "Natural below the ornament", "", "accidental turn markings");
    add("any", "fingering.set", {}, "Fingerings", "Fingering", "finger number playing technique pima");
    add("any", "text.set", {}, "Text above this staff", "Text", "words instruction pizz arco technique staff free");
    add("any", "text.all", {}, "Text for everybody, above this bar", "For everybody", "words instruction system text free");
    add("any", "grace.set", {}, "Grace notes before this note", "Grace notes", "acciaccatura appoggiatura small ornament");
    add("any", "grace.slash", {}, "Slash through grace notes on or off", "Slash", "acciaccatura appoggiatura short long");
    add("any", "mark.slur", {}, "Slur over the selection, or to the next note", "Slur", "legato phrase markings");
    add("any", "rehearsal.toggle", {}, "Rehearsal mark on or off", "Rehearsal mark", "letter section markings");
    add("any", "mark.reset", {}, "Put markings back at their standard height", "Put back", "snap reset default position markings");
    add("any", "mark.clear", {}, "Remove dynamics, lines, slurs and signs", "Remove", "clear delete markings");
    add("any", "lyrics.set", {}, "Lyrics", "Lyrics", "words text syllables sing");
    add("any", "lyrics.set", {{"verse", "2"}}, "Lyrics, second verse", "Verse 2", "words text syllables sing");
    add("any", "chords.set", {}, "Chord symbols", "", "harmony changes Am7");
    add("any", "tempo.set", {}, "Tempo", "", "speed bpm metronome allegro");
    for (const char* voice : {"1", "2", "3", "4"})
        add("any", "voice.set", {{"voice", voice}}, std::string("Voice ") + voice, "", "layer");
    add("any", "instrument.add", {}, "Add an instrument", "", "staff part new");
    add("any", "instrument.remove", {}, "Remove this instrument", "", "staff part delete");
    add("any", "instrument.move", {{"by", "-1"}}, "Move this instrument up", "", "staff part order");
    add("any", "instrument.move", {{"by", "1"}}, "Move this instrument down", "", "staff part order");
    add("any", "view.concertPitch", {}, "Concert pitch on or off", "", "transposing instruments written sounding");
    add("any", "range.next", {}, "Next note out of range", "", "too high low warning check instrument");
    add("any", "select.all", {}, "Select everything", "", "all whole score");
    add("any", "select.voice", {}, "Select one voice or all voices", "", "selection filter layer");
    add("any", "music.copy", {{"else", "note"}}, "Copy");
    add("any", "music.cut", {{"else", "note"}}, "Cut");
    add("any", "music.paste", {}, "Paste");
    add("any", "music.delete", {{"else", "note"}}, "Delete", "", "clear empty remove");
    add("any", "bars.insert", {}, "Insert bars", "", "measure add new");
    add("any", "bars.append", {}, "Add a bar at the end", "", "measure append new");
    add("any", "bars.remove", {{"else", "bar"}}, "Remove bars from every staff", "", "measure delete");
    add("any", "cursor.note", {{"by", "-1"}}, "Previous note", "", "left back");
    add("any", "cursor.note", {{"by", "1"}}, "Next note", "", "right forward");
    add("any", "cursor.bar", {{"by", "-1"}}, "Previous bar", "", "measure left back");
    add("any", "cursor.bar", {{"by", "1"}}, "Next bar", "", "measure right forward");
    add("any", "cursor.staff", {{"by", "-1"}}, "Staff above", "", "instrument up");
    add("any", "cursor.staff", {{"by", "1"}}, "Staff below", "", "instrument down");
    add("any", "cursor.note", {{"by", "-1"}, {"extend", "1"}}, "Select to the previous note", "", "extend selection left");
    add("any", "cursor.note", {{"by", "1"}, {"extend", "1"}}, "Select to the next note", "", "extend selection right");
    add("any", "cursor.bar", {{"by", "-1"}, {"extend", "1"}}, "Select to the previous bar", "", "extend selection measure left");
    add("any", "cursor.bar", {{"by", "1"}, {"extend", "1"}}, "Select to the next bar", "", "extend selection measure right");
    add("any", "cursor.staff", {{"by", "-1"}, {"extend", "1"}}, "Select to the staff above", "", "extend selection up");
    add("any", "cursor.staff", {{"by", "1"}, {"extend", "1"}}, "Select to the staff below", "", "extend selection down");
    add("any", "note.move", {{"steps", "1"}}, "Step up", "", "pitch higher");
    add("any", "note.move", {{"steps", "-1"}}, "Step down", "", "pitch lower");
    add("any", "note.move", {{"semitones", "1"}}, "Semitone up", "", "pitch higher chromatic half");
    add("any", "note.move", {{"semitones", "-1"}}, "Semitone down", "", "pitch lower chromatic half");
    add("any", "note.move", {{"steps", "7"}}, "Octave up", "", "higher");
    add("any", "note.move", {{"steps", "-7"}}, "Octave down", "", "lower");
    add("any", "app.cheatSheet", {}, "Cheat sheet of all keys", "All keys", "help shortcuts print");
    add("any", "app.keys", {}, "Change keys", "", "shortcuts bindings rebind presets musescore sibelius");
    add("any", "app.preferences", {}, "Preferences", "", "settings options theme paper size contrast keys keypad");
    add("any", "app.news", {}, "What\u2019s new in Toccata", "", "changes version update release help whats what's");
    add("any", "app.keypad", {}, "Show or hide the Keypad", "", "number pad");
    add("any", "app.keypadMove", {}, "Move the Keypad to another corner", "", "number pad position window");
    add("any", "app.keypadPage", {{"by", "1"}}, "Next Keypad page", "", "number pad");
    add("any", "app.keypadPage", {{"by", "-1"}}, "Previous Keypad page", "", "number pad");
    add("any", "view.zoom", {{"by", "1"}}, "Zoom in", "", "larger bigger");
    add("any", "view.zoom", {{"by", "-1"}}, "Zoom out", "", "smaller");
    add("any", "view.zoom", {{"by", "0"}}, "Normal zoom", "", "reset 100%");
    add("any", "view.size", {{"by", "1"}}, "Larger interface", "", "scale text bigger accessibility");
    add("any", "view.size", {{"by", "-1"}}, "Smaller interface", "", "scale text accessibility");
    add("any", "view.theme", {{"name", "light"}}, "Theme: light", "", "colours colors white appearance day");
    add("any", "view.theme", {{"name", "dark"}}, "Theme: dark", "", "colours colors black appearance night mode");
    add("any", "view.theme", {{"name", "system"}}, "Theme: follow Windows", "", "colours colors system automatic light dark appearance");
    add("any", "view.paper", {}, "White or dark score paper", "", "theme colours colors background");
    add("any", "view.contrast", {}, "High contrast on or off", "", "dark colours colors accessibility");
    add("any", "app.menu", {}, "Open the menu bar", "", "file edit view add format tools help");

    // Repeats, clefs and the pickup bar
    add("any", "repeat.start", {}, "Start a repeat at this bar", "Start repeat", "repeat sign barline");
    add("any", "repeat.end", {}, "End a repeat after this bar", "End repeat", "repeat sign barline");
    add("any", "repeat.around", {}, "Repeat signs around the selection", "Both repeats", "repeat sign barline start end");
    add("any", "repeat.times", {}, "How often a repeat is played", "Times", "repeat count 3x");
    for (const char* number : {"1", "2", "3"})
        add("any", "ending.set", {{"text", number}}, std::string("Ending ") + number, std::string("Ending ") + number, "volta repeat bracket first second third");
    add("any", "ending.ask", {}, "Another ending, or no ending", "Other ending", "volta repeat bracket 1, 2 remove");
    add("any", "sign.toggle", {{"sign", "segno"}}, "Segno", "Segno", "sign jump D.S. repeat");
    add("any", "sign.toggle", {{"sign", "coda"}}, "Coda", "Coda", "sign jump repeat");
    add("any", "sign.toggle", {{"sign", "toCoda"}}, "To Coda", "To Coda", "sign jump repeat");
    add("any", "sign.toggle", {{"sign", "fine"}}, "Fine", "Fine", "sign end repeat");
    for (const auto& [text, hint] : {std::pair("D.C.", ""), {"D.C. al Fine", "D.C. al Fine"}, {"D.C. al Coda", "D.C. al Coda"}, {"D.S.", ""},
                                     {"D.S. al Fine", "D.S. al Fine"}, {"D.S. al Coda", "D.S. al Coda"}})
        add("any", "jump.toggle", {{"text", text}}, text, hint, text[2] == 'C' ? "da capo jump repeat dc" : "dal segno jump repeat ds");
    add("any", "clef.set", {{"clef", "treble"}}, "Treble clef from here on", "Treble clef", "g clef change violin");
    add("any", "clef.set", {{"clef", "bass"}}, "Bass clef from here on", "Bass clef", "f clef change");
    add("any", "clef.set", {{"clef", "alto"}}, "Alto clef from here on", "Alto clef", "c clef change viola");
    add("any", "clef.set", {{"clef", "tenor"}}, "Tenor clef from here on", "Tenor clef", "c clef change cello");
    add("any", "clef.set", {{"clef", ""}}, "Remove the clef change", "No clef change", "clefs delete");
    add("any", "pickup.set", {}, "Pickup bar", "Pickup bar", "upbeat anacrusis incomplete measure start");

    // Several scores
    add("any", "file.close", {}, "Close the score", "", "file tab");
    add("any", "file.turn", {{"by", "1"}}, "Next open score", "", "tab switch file");
    add("any", "file.turn", {{"by", "-1"}}, "Previous open score", "", "tab switch file");

    // After an action that needs to know how much music
    add("target", "target", {{"value", "note"}}, "Notes", "Notes");
    add("target", "target", {{"value", "bar"}}, "Bars", "Bars", "measures");
    add("target", "target", {{"value", "staff"}}, "The whole staff", "Whole staff");

    // Second Keypad page
    add("pad2", "note.move", {{"steps", "1"}}, "Step up");
    add("pad2", "note.move", {{"steps", "-1"}}, "Step down");
    add("pad2", "note.move", {{"steps", "7"}}, "Octave up");
    add("pad2", "note.move", {{"steps", "-7"}}, "Octave down");
    add("pad2", "cursor.note", {{"by", "-1"}}, "Previous note");
    add("pad2", "cursor.note", {{"by", "1"}}, "Next note");
    add("pad2", "cursor.bar", {{"by", "-1"}}, "Previous bar");
    add("pad2", "cursor.bar", {{"by", "1"}}, "Next bar");
    add("pad2", "cursor.staff", {{"by", "-1"}}, "Staff above");
    add("pad2", "cursor.staff", {{"by", "1"}}, "Staff below");
    add("pad2", "play.toggle", {}, "Play or stop");
    add("pad2", "edit.undo", {}, "Undo");
    return out;
}

} // namespace

const std::vector<Action>& allActions()
{
    static const std::vector<Action> actions = makeActions();
    return actions;
}

int findAction(const std::string& mode, const std::string& command, const Args& args)
{
    const std::vector<Action>& all = allActions();
    const auto it = std::ranges::find_if(all, [&](const Action& a) {
        return a.mode == mode && a.command == command && a.args.all() == args.all();
    });
    return it == all.end() ? -1 : int(it - all.begin());
}

std::string modeTitle(const std::string& mode)
{
    if (mode == "write")
        return "Write mode";
    if (mode == "edit")
        return "Edit mode";
    if (mode == "target")
        return "After an action and a count";
    if (mode == "pad2")
        return "Keypad page 2";
    return "Both modes";
}

bool takesSequences(const std::string& mode)
{
    return mode != "target" && mode != "pad2";
}

std::optional<int> searchScore(const Action& action, const std::string& text)
{
    const std::string title = lower(action.title);
    const std::string all = " " + title + " " + lower(action.words);
    const std::string wanted = lower(text);
    std::stringstream words(wanted);
    int score = 0;
    for (std::string word; words >> word;) {
        if (all.find(" " + word) == std::string::npos) {
            if (all.find(word) == std::string::npos)
                return std::nullopt;
            score += 10;
        }
        if (title.find(word) == std::string::npos)
            score += 3;
    }
    const size_t first = wanted.find_first_not_of(' ');
    if (first != std::string::npos && !title.starts_with(wanted.substr(first)))
        score += 1;
    return score;
}

} // namespace toccata
