#pragma once
#include "input/keymap.h"
#include "input/scoretext.h"

namespace toccata {

struct Hint {
    std::vector<std::string> keys; // each can be pressed, unless it stands for several ("1-9")
    std::string label;
};

// Turns key presses into commands: modes, key sequences, and action-count-target ("R 8 M").
class InputEngine {
public:
    InputEngine(Editor& editor, const CommandRegistry& commands, KeyMap keymap);

    // Handles one key, named as in the key map.
    void press(const std::string& key);

    // Takes effect at once, and forgets a half-typed action.
    void setKeymap(KeyMap keymap);
    const KeyMap& keymap() const { return m_keymap; }
    // The page of the number pad: 1, or 2 where its keys move around.
    void setKeypadPage(int page) { m_keypadPage = page; }
    int keypadPage() const { return m_keypadPage; }

    // What a key does now if nothing is half typed, or null.
    const Binding* bindingFor(const std::string& key) const;
    // Whether holding the key down may repeat it: only for moving around.
    bool mayRepeat(const std::string& key) const;
    // The keys to show for an action, best first: those of this mode before those for both.
    std::vector<std::string> keysFor(const std::string& command, const Args& args = {}) const;

    // Runs a command that does not come from a key, such as one from a menu or the mouse.
    void run(const std::string& command, const Args& args = {});

    // The question being asked, if any. The window shows a text box and calls submit or cancel.
    PromptKind prompt() const { return m_prompt; }
    void submitPrompt(const std::string& text);
    void chooseSendTarget(int staff);
    void chooseInstrument(const std::string& id);
    void cancelPrompt();

    // The text that is typed in the score, if the question is one of those; otherwise it has a window.
    const ScoreText* typing() const { return m_text ? &*m_text : nullptr; }
    // The score as it would be with the text that is typed so far.
    Score preview() const;
    // What the text field holds now. Returns whether it has to show another word; see ScoreText::type().
    bool type(const std::string& text);
    bool moveTyping(int by);
    // Writes the text and goes on with the next verse, or the one before, from the first note again.
    void typeVerse(int by);
    // Writes the text. False if it is not right yet; then the question stays.
    bool finishTyping();

    // Forgets a half-typed action or key sequence.
    void reset();

    // Keys typed so far of an unfinished action, such as "R 8".
    std::string pendingText() const;
    // Feedback from the last action. Empty when there is nothing to say.
    const std::string& message() const { return m_message; }
    bool messageIsError() const { return m_messageIsError; }
    // Keys that make sense now.
    std::vector<Hint> hints() const;
    // What the unfinished keys are for, such as "Markings".
    std::string pendingTitle() const;

private:
    std::string modeName() const;
    void start(const Command& command, const Args& args, const std::string& keys);
    void execute(const Command& command, const Args& args);
    void pressAfterAction(const std::string& key);
    void say(const std::string& message, bool isError = false);

    Editor& m_editor;
    const CommandRegistry& m_commands;
    KeyMap m_keymap;

    int m_keypadPage = 1;
    std::string m_sequence;             // keys of an unfinished sequence
    const Command* m_action = nullptr;  // waiting for a count and target, or for the prompt
    Args m_args;
    std::string m_actionKeys;
    std::string m_count;
    void askNow();

    PromptKind m_prompt = PromptKind::None;
    std::optional<ScoreText> m_text;
    std::string m_message;
    bool m_messageIsError = false;
};

} // namespace toccata
