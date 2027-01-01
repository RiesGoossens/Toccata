#pragma once
#include "commands/editor.h"

#include <functional>
#include <string_view>

namespace toccata {

// Named arguments, kept as text so key maps, prompts and scripts can all supply them.
class Args {
public:
    Args() = default;
    Args(std::initializer_list<std::pair<const std::string, std::string>> values) : m_values(values) {}

    Args(const std::map<std::string, std::string>& values) : m_values(values) {}

    void set(const std::string& name, const std::string& value) { m_values[name] = value; }
    bool has(const std::string& name) const { return m_values.contains(name); }
    void remove(const std::string& name) { m_values.erase(name); }
    const std::map<std::string, std::string>& all() const { return m_values; }
    std::string text(const std::string& name) const;
    std::optional<int> number(const std::string& name) const;

private:
    std::map<std::string, std::string> m_values;
};

struct Result {
    bool ok = true;
    std::string message;

    static Result fail(std::string why) { return {false, std::move(why)}; }
};

enum class CommandKind {
    Edit,     // changes the score; one undo step
    Navigate, // moves the cursor or changes mode or input settings
    App,      // undo, redo, playback
};

// Text the user must supply before the command can run.
enum class PromptKind { None, GoTo, SendTo, Transpose, Key, Time, Lyrics, Chords, Tempo, Instrument, Title, Composer,
                        Graces, Ending, Times, Pickup, Text, BarText, Fingering };

struct Command {
    std::string id;
    std::string title;
    CommandKind kind = CommandKind::Navigate;
    std::function<Result(Editor&, const Args&)> run;
    // Acts on `count` and `target` (note, bar or staff) from the cursor if they are given, or else on
    // the selection. Without either, on one of `else`, which is a target too.
    bool needsRange = false;
    PromptKind prompt = PromptKind::None;
    std::string promptArg = {}; // the argument that the typed text becomes
    // Why it cannot run now, or an empty string.
    std::function<std::string(const Editor&)> unavailable = {};
};

// The only way to act on an Editor. Keyboard, mouse, palette and AI all come through here.
class CommandRegistry {
public:
    CommandRegistry();

    const Command* find(std::string_view id) const;
    const std::vector<Command>& all() const { return m_commands; }
    Result execute(Editor& editor, std::string_view id, const Args& args = {}) const;
    // While a marking is chosen, keys that move or delete a note do that to the marking. This is the
    // command that takes the place of another then, or nullptr.
    const Command* forMark(const Editor& editor, std::string_view id, Args& args) const;

    CommandRegistry(const CommandRegistry&) = delete; // commands refer to it
    CommandRegistry& operator=(const CommandRegistry&) = delete;

private:
    Result repeatLast(Editor& editor) const;

    std::vector<Command> m_commands;
};

// What the text box starts with for a question, so that lyrics and the like can be corrected.
std::string promptStart(const Editor& editor, PromptKind kind);

// The notes that a marking goes to: the selection, or else the current one.
Range rangeForMarks(const Editor& editor);

// Which marking, as arguments for "mark.select" and "mark.place".
Args markArgs(const MarkRef& mark);

// The staves that the current music can be sent to and whose name matches `filter`, best first.
// The source staff is left out, so "vio" finds the viola when sending from the violin.
std::vector<int> sendTargets(const Editor& editor, const std::string& filter);

} // namespace toccata
