#include "input/input.h"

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
}

std::string InputEngine::pendingText() const
{
    if (!m_sequence.empty())
        return m_sequence;
    if (!m_action || m_prompt != PromptKind::None)
        return {};
    return m_count.empty() ? m_actionKeys : m_actionKeys + " " + m_count;
}

void InputEngine::press(const std::string& key)
{
    if (m_prompt != PromptKind::None)
        return; // the text box has the keyboard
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
    if (const Binding* binding = m_keymap.find(modeName(), keys)) {
        if (const Command* command = m_commands.find(binding->command))
            start(*command, binding->args, keys);
        else
            say("The key map names an unknown command: " + binding->command, true);
    } else if (m_keymap.isPrefix(modeName(), keys)) {
        m_sequence = keys;
    } else {
        say(keys + " does nothing in " + modeName() + " mode.", true);
    }
}

void InputEngine::run(const std::string& command, const Args& args)
{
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
        say(typed + " " + key + " is not complete. Type a count, then N, M or A.", true);
        return;
    }
    Args args = m_args;
    args.set("count", m_count.empty() ? "1" : m_count);
    args.set("target", binding->args.text("value"));
    const Command* command = m_action;
    if (command->prompt != PromptKind::None) {
        m_args = args;
        m_prompt = command->prompt;
        return;
    }
    reset();
    execute(*command, args);
}

void InputEngine::start(const Command& command, const Args& args, const std::string& keys)
{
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
        m_prompt = command.prompt;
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

void InputEngine::chooseSendTarget(int staff)
{
    if (m_prompt != PromptKind::SendTo)
        return;
    m_args.set("toStaff", std::to_string(staff));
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
    const auto add = [&](const std::string& mode, const std::string& prefix) {
        for (const Binding& b : m_keymap.all()) {
            if (b.mode != mode || b.hint.empty() || !b.keys.starts_with(prefix))
                continue;
            const std::string keys = b.keys.substr(prefix.size());
            if (prefix.empty() && keys.find(' ') != std::string::npos)
                continue;
            // Bindings with the same label share one hint: "A B C  Note".
            if (!out.empty() && out.back().label == b.hint)
                out.back().keys.push_back(keys);
            else
                out.push_back({{keys}, b.hint});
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
    if (!m_sequence.empty()) {
        add(modeName(), m_sequence + " ");
        out.push_back({{"Esc"}, "Cancel"});
        return out;
    }
    add(modeName(), "");
    for (const auto& [keys, label] : m_keymap.sequenceHints(modeName()))
        out.push_back({{keys}, label});
    add("any", "");
    return out;
}

} // namespace toccata
