#pragma once
#include "model/marks.h"
#include "model/score.h"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace toccata {

enum class Mode { Edit, Write };

// What commands need from playback. The app supplies the real one, tests a fake.
class Transport {
public:
    virtual ~Transport() = default;
    // Returns an error for the user, or an empty string.
    virtual std::string play(const Score& score, Moment from) = 0;
    virtual void stop() = 0;
    virtual bool isPlaying() const = 0;
};

// What the file commands need from the app, which shows the windows for them.
class FileActions {
public:
    virtual ~FileActions() = default;
    virtual void newScore() = 0;
    virtual void open() = 0;
    virtual void save() = 0;
    virtual void saveAs() = 0;
    virtual void exportMusicXml() = 0;
    virtual void print() = 0;
    virtual void closeScore() = 0;
    virtual void turnScore(int by) = 0; // to the next open score, or the one before
};

// What the commands for the window need from the app.
class WindowActions {
public:
    virtual ~WindowActions() = default;
    virtual void showPalette() = 0;
    virtual void showKeys() = 0;
    virtual void showCheatSheet() = 0;
    virtual void showPreferences() = 0;
    virtual void showNews() = 0;
    virtual void toggleKeypad() = 0;
    virtual void turnKeypad(int by) = 0;
    virtual void zoom(int by) = 0;       // 0 goes back to normal
    virtual void resizeInterface(int by) = 0;
    virtual void toggleContrast() = 0;
    virtual void chooseTheme(const std::string& name) = 0; // "light", "dark" or "system"
    virtual void togglePaper() = 0;
    virtual void openMenu() = 0;
    virtual void moveKeypad() = 0;
};

// Copied music: the score it came from, which is cheap to keep, and where it is in there.
struct Clipping {
    Score score;
    Range range;
};

// The end of the selection that stays put while the cursor moves the other one.
struct Anchor {
    int staff = 0;
    Moment at;
    bool keep = false;      // started with V: every movement extends the selection until Esc
    bool wholeBars = false; // the last movement was by bar
};

// An edit that can be done again somewhere else.
struct RepeatableEdit {
    std::string command;
    std::map<std::string, std::string> args;
};

// Everything that undo restores.
struct Document {
    Score score;
    int staff = 0;
    int voice = 0;
    Moment cursor;                    // in write mode, where the next note goes
    std::optional<Range> selection;
    std::optional<Moment> lastEntered; // the note just written, which J, K and arrows act on
    // A slur that is being written: it starts at the next note, or did at this one.
    bool slurNext = false;
    std::optional<Moment> slurFrom;
    // The marking that is chosen, which arrows and Delete then act on.
    std::optional<MarkRef> mark;
};

// The open score plus the state of the user's session. Only commands change it.
class Editor {
public:
    explicit Editor(Score score, Transport* transport = nullptr, FileActions* files = nullptr,
                    WindowActions* window = nullptr);

    // Starts over with another score. Copied music and note length stay.
    void open(Score score);
    // Puts a score aside, with its undo history and where the user is in it, and goes on with the one
    // that was kept there.
    struct Session;
    void swap(Session& kept);

    Document doc;
    Mode mode = Mode::Edit;
    Duration inputDuration;
    std::optional<int> inputAccidental; // applies to the next note only
    int inputTuplet = 0; // 3 for triplets, 5 for quintuplets, 0 for normal notes
    std::optional<Anchor> anchor;
    std::optional<Clipping> clipboard;
    std::optional<RepeatableEdit> lastEdit;
    Transport* transport;
    FileActions* files;
    WindowActions* window;

    const Score& score() const { return doc.score; }

    // The note or rest that pitch, length and accidental commands act on.
    Moment currentMoment() const;
    const Event* currentEvent() const;

    // Saves the state before an edit as one undo step.
    void pushUndo(Document before);
    bool undo();
    bool redo();
    bool canUndo() const { return !m_undo.empty(); }
    bool canRedo() const { return !m_redo.empty(); }

    // Where the user is, in words. Shown in the status bar and read by screen readers.
    std::string describePosition() const;

private:
    std::vector<Document> m_undo;
    std::vector<Document> m_redo;
};

struct Editor::Session {
    Document doc;
    Mode mode = Mode::Edit;
    std::optional<Anchor> anchor;
    std::vector<Document> undo;
    std::vector<Document> redo;
};

} // namespace toccata
