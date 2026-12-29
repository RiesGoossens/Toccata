#pragma once
#include "commands/commands.h"

#include <string>
#include <vector>

namespace toccata {

// Keys are written as in the settings file: "A", "Shift+A", "Ctrl+Up", "5", "Num5", "NumEnter", ".".
// A binding can be a sequence of keys separated by spaces, such as "Q 5".

struct Binding {
    std::string mode; // "any", "write", "edit", or "target" (after R, S or T, waiting for what to act on)
    std::string keys;
    std::string command;
    Args args;
    std::string hint; // short label for the hint bar; empty to leave it out
};

class KeyMap {
public:
    // Throws std::runtime_error with a readable message if the file is not valid.
    static KeyMap fromJson(const std::string& json);

    // A binding for these exact keys. A mode's own binding wins over one for "any".
    const Binding* find(const std::string& mode, const std::string& keys) const;
    // Whether some binding starts with these keys and continues.
    bool isPrefix(const std::string& mode, const std::string& keys) const;
    // Labels for the first keys of sequences, such as "Q".
    std::vector<std::pair<std::string, std::string>> sequenceHints(const std::string& mode) const;
    const std::vector<Binding>& all() const { return m_bindings; }

private:
    std::vector<Binding> m_bindings;
    std::vector<Binding> m_sequences; // only mode, keys and hint are used
};

} // namespace toccata
