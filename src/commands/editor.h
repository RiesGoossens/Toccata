#pragma once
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

// Everything that undo restores.
struct Document {
    Score score;
    int staff = 0;
    int voice = 0;
    Moment cursor;                    // in write mode, where the next note goes
    std::optional<Range> selection;
    std::optional<Moment> lastEntered; // the note just written, which J, K and arrows act on
};

// The open score plus the state of the user's session. Only commands change it.
class Editor {
public:
    explicit Editor(Score score, Transport* transport = nullptr);

    Document doc;
    Mode mode = Mode::Edit;
    Duration inputDuration;
    std::optional<int> inputAccidental; // applies to the next note only
    Transport* transport;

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

} // namespace toccata
