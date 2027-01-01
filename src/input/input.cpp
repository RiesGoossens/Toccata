#include "input/input.h"

#include <algorithm>
#include <utility>

namespace toccata {

InputEngine::InputEngine(Editor& editor, const CommandRegistry& commands, KeyMap keymap)
    : m_editor(editor), m_commands(commands), m_keymap(std::move(keymap))
{
}

std::string InputEngine::modeName() const
{
    return m_editor.mode == Mode::Write ? "write" : "edit";
}

void InputEngine::say(const std::string& message, bool isError)
{
    m_message = message;
    m_messageIsError = isError;
}

void InputEngine::reset()
{
    m_sequence.clear();
    m_action = nullptr;
    m_args = {};
    m_actionKeys.clear();
    m_count.clear();
    m_prompt = PromptKind::None;
    m_text.reset();
}

std::string InputEngine::pendingText() const
{
    if (!m_sequence.empty())
        return m_sequence;
    if (!m_action || m_prompt != PromptKind::None)
        return {};
    return m_count.empty() ? m_actionKeys : m_actionKeys + " " + m_count;
}

std::string InputEngine::pendingTitle() const
{
    if (!m_sequence.empty())
        return m_keymap.sequenceLabel(m_sequence);
    if (pendingText().empty())
        return {};
    const Binding* binding = m_keymap.find(modeName(), m_actionKeys);
    return binding ? binding->what().title : "";
}

void InputEngine::setKeymap(KeyMap keymap)
{
    reset();
    m_keymap = std::move(keymap);
}

const Binding* InputEngine::bindingFor(const std::string& key) const
{
    if (m_keypadPage == 2) {
        if (const Binding* binding = m_keymap.find("pad2", key))
            return binding;
    }
    return m_keymap.find(modeName(), key);
}

bool InputEngine::mayRepeat(const std::string& key) const
{
    if (m_action || !m_sequence.empty() || m_prompt != PromptKind::None)
        return false;
    const Binding* binding = bindingFor(key);
    if (!binding)
        return false;
    const std::string& command = binding->what().command;
    return command == "note.move" || command == "cursor.note" || command == "cursor.bar" || command == "cursor.staff"
        || command == "view.zoom";
}

std::vector<std::string> InputEngine::keysFor(const std::string& command, const Args& args) const
{
    std::vector<std::string> out;
    for (const std::string& mode : {modeName(), std::string("any")}) {
        if (const int action = findAction(mode, command, args); action >= 0) {
            const std::vector<std::string> keys = m_keymap.keysOf(action);
            out.insert(out.end(), keys.begin(), keys.end());
        }
    }
    // Not everyone has a number pad.
    std::ranges::stable_partition(out, [](const std::string& k) { return k.find("Num") == std::string::npos; });
    return out;
}

void InputEngine::press(const std::string& key)
{
    if (m_prompt != PromptKind::None) {
        // The text has the keyboard. What cannot be text, such as Ctrl+S, comes after it.
        const bool command = key.starts_with("Ctrl+") || key.starts_with("Alt+") || (key.size() > 1 && key[0] == 'F');
        if (!m_text || !command || !finishTyping())
            return;
    }
    say("");
    if (m_action) {
        pressAfterAction(key);
        return;
    }
    if (!m_sequence.empty() && key == "Esc") {
        reset();
        return;
    }
    const std::string keys = m_sequence.empty() ? key : m_sequence + " " + key;
    m_sequence.clear();
    if (const Binding* binding = keys == key ? bindingFor(key) : m_keymap.find(modeName(), keys)) {
        const Action& action = binding->what();
        if (const Command* command = m_commands.find(action.command))
            start(*command, action.args, keys);
        else
            say("Unknown command: " + action.command, true);
    } else if (m_keymap.isPrefix(modeName(), keys)) {
        m_sequence = keys;
    } else {
        say(keysForDisplay(keys) + " does nothing in " + modeName() + " mode.", true);
    }
}

void InputEngine::run(const std::string& command, const Args& args)
{
    if (!finishTyping())
        return;
    reset();
    say("");
    if (const Command* found = m_commands.find(command))
        start(*found, args, found->title);
    else
        say("Unknown command: " + command, true);
}

void InputEngine::pressAfterAction(const std::string& key)
{
    if (key == "Esc") {
        reset();
        return;
    }
    const bool digit = key.size() == 1 && key[0] >= '0' && key[0] <= '9';
    if (digit && !(key == "0" && m_count.empty()) && m_count.size() < 4) {
        m_count += key;
        return;
    }
    const Binding* binding = m_keymap.find("target", key);
    if (!binding) {
        const std::string typed = pendingText();
        reset();
        std::string targets;
        for (const Action& a : allActions()) {
            if (a.mode != "target")
                continue;
            for (const std::string& k : m_keymap.keysOf(findAction(a.mode, a.command, a.args)))
                targets += (targets.empty() ? "" : ", ") + k;
        }
        say(typed + " " + keysForDisplay(key) + " is not complete. Type a count, then one of " + targets + ".", true);
        return;
    }
    Args args = m_args;
    args.set("count", m_count.empty() ? "1" : m_count);
    args.set("target", binding->what().args.text("value"));
    const Command* command = m_action;
    if (command->prompt != PromptKind::None) {
        m_args = args;
        askNow();
        return;
    }
    reset();
    execute(*command, args);
}

void InputEngine::start(const Command& command, const Args& args, const std::string& keys)
{
    if (Args changed = args; const Command* other = m_commands.forMark(m_editor, command.id, changed)) {
        execute(*other, changed);
        return;
    }
    if (command.unavailable) {
        if (const std::string reason = command.unavailable(m_editor); !reason.empty()) {
            say(reason, true);
            return;
        }
    }
    const bool waitForTarget = command.needsRange && !m_editor.doc.selection && !args.has("else");
    if (!waitForTarget && command.prompt == PromptKind::None) {
        execute(command, args);
        return;
    }
    m_action = &command;
    m_args = args;
    m_actionKeys = keys;
    if (!waitForTarget)
        askNow();
}

void InputEngine::askNow()
{
    m_prompt = m_action->prompt;
    m_text = ScoreText::begin(m_editor, m_prompt, m_args);
}

void InputEngine::execute(const Command& command, const Args& args)
{
    const Result result = m_commands.execute(m_editor, command.id, args);
    say(result.message, !result.ok);
}

void InputEngine::submitPrompt(const std::string& text)
{
    if (m_prompt == PromptKind::None)
        return;
    Args args = m_args;
    args.set(m_action->promptArg, text);
    const Result result = m_commands.execute(m_editor, m_action->id, args);
    say(result.message, !result.ok);
    if (result.ok)
        reset(); // otherwise the question stays open so the user can correct the text
}

bool InputEngine::type(const std::string& text)
{
    say("");
    return m_text && m_text->type(text);
}

bool InputEngine::moveTyping(int by)
{
    return m_text && m_text->move(by);
}

Score InputEngine::preview() const
{
    if (!m_text || !m_text->changed())
        return m_editor.score();
    for (const std::string& text : {m_text->text(), m_text->textWithoutWord()}) {
        Editor trial(m_editor.score());
        trial.doc = m_editor.doc;
        trial.mode = m_editor.mode;
        Args args = m_args;
        args.set(m_action->promptArg, text);
        if (m_action->run(trial, args).ok)
            return trial.score();
    }
    return m_editor.score();
}

bool InputEngine::finishTyping()
{
    if (!m_text)
        return true;
    if (!m_text->changed()) {
        cancelPrompt();
        return true;
    }
    Args args = m_args;
    args.set(m_action->promptArg, m_text->text());
    const Result result = m_commands.execute(m_editor, m_action->id, args);
    say(result.message, !result.ok);
    if (result.ok)
        reset();
    return result.ok;
}

void InputEngine::typeVerse(int by)
{
    if (!m_text || !m_text->hasVerses())
        return;
    const int verse = m_text->verse() + by;
    if (verse < 0 || verse >= mostVerses)
        return;
    const Command* command = m_action;
    Args args = m_args;
    args.set("verse", std::to_string(verse + 1));
    if (finishTyping())
        start(*command, args, command->title);
}

void InputEngine::chooseSendTarget(int staff)
{
    if (m_prompt != PromptKind::SendTo)
        return;
    m_args.set("toStaff", std::to_string(staff));
    submitPrompt("");
}

void InputEngine::chooseInstrument(const std::string& id)
{
    if (m_prompt != PromptKind::Instrument)
        return;
    m_args.set("id", id);
    submitPrompt("");
}

void InputEngine::cancelPrompt()
{
    say("");
    reset();
}

std::vector<Hint> InputEngine::hints() const
{
    std::vector<Hint> out;
    const std::vector<Action>& actions = allActions();
    // One key for each action that starts with `prefix`, preferably not one on the number pad.
    const auto add = [&](const std::string& mode, const std::string& prefix) {
        for (size_t i = 0; i < actions.size(); ++i) {
            if (actions[i].mode != mode || actions[i].hint.empty())
                continue;
            std::string best;
            for (const std::string& keys : m_keymap.keysOf(int(i))) {
                const std::string rest = keys.starts_with(prefix) ? keys.substr(prefix.size()) : "";
                if (rest.empty())
                    continue;
                if (rest.find(' ') != std::string::npos) {
                    best.clear(); // the start of the sequence has its own hint
                    break;
                }
                if (best.empty() || (best.starts_with("Num") && !rest.starts_with("Num")))
                    best = rest;
            }
            if (best.empty())
                continue;
            // Actions with the same label share one hint: "H L  Note".
            if (!out.empty() && out.back().label == actions[i].hint)
                out.back().keys.push_back(best);
            else
                out.push_back({{best}, actions[i].hint});
        }
    };
    if (m_prompt != PromptKind::None)
        return {{{"Enter"}, "Confirm"}, {{"Esc"}, "Cancel"}};
    if (m_action) {
        out.push_back({{"1-9"}, "Count"});
        add("target", "");
        out.push_back({{"Esc"}, "Cancel"});
        return out;
    }
    const std::string mode = modeName();
    if (!m_sequence.empty()) {
        add(mode, m_sequence + " ");
        add("any", m_sequence + " ");
        out.push_back({{"Esc"}, "Cancel"});
        return out;
    }
    add(mode, "");
    std::vector<std::string> starts;
    for (const Binding& b : m_keymap.all()) {
        const size_t space = b.keys.find(' ');
        if (space == std::string::npos || (b.what().mode != mode && b.what().mode != "any"))
            continue;
        const std::string start = b.keys.substr(0, space);
        if (std::ranges::find(starts, start) == starts.end())
            starts.push_back(start);
    }
    for (const std::string& start : starts)
        out.push_back({{start}, m_keymap.sequenceLabel(start)});
    add("any", "");
    return out;
}

} // namespace toccata
