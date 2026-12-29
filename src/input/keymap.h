#pragma once
#include "input/actions.h"

namespace toccata {

// Keys are written as in the settings file: "A", "Shift+A", "Ctrl+Up", "5", "Num5", "NumEnter", ".".
// A binding can be a sequence of keys separated by spaces, such as "Q 5".

// Whether a key press can have this name. Symbols and number pad keys never have "Shift+".
bool isKeyName(const std::string& key);
// Each key of a sequence is a key name.
bool isKeySequence(const std::string& keys);
// Whether pressing one gets in the way of the other: they are the same, or one starts the other.
bool keysClash(const std::string& a, const std::string& b);
// For people: arrows instead of "Left", "Num 5" instead of "Num5".
std::string keysForDisplay(const std::string& keys);

struct Binding {
    std::string keys;
    int action = 0; // in allActions()

    const Action& what() const { return allActions()[action]; }
};

class KeyMap {
public:
    // Throws std::runtime_error with a readable message if the file is not valid.
    static KeyMap fromJson(const std::string& json);
    KeyMap() = default;
    KeyMap(std::vector<Binding> bindings, std::vector<std::pair<std::string, std::string>> sequences)
        : m_bindings(std::move(bindings)), m_sequences(std::move(sequences)) {}

    // A binding for these exact keys. A mode's own binding wins over one for "any".
    const Binding* find(const std::string& mode, const std::string& keys) const;
    // Whether some binding starts with these keys and continues.
    bool isPrefix(const std::string& mode, const std::string& keys) const;
    // The keys of an action, in the order of the file.
    std::vector<std::string> keysOf(int action) const;
    // A label for keys that only start sequences, such as "Q".
    std::string sequenceLabel(const std::string& keys) const;

    const std::vector<Binding>& all() const { return m_bindings; }
    const std::vector<std::pair<std::string, std::string>>& sequences() const { return m_sequences; }

private:
    std::vector<Binding> m_bindings;
    std::vector<std::pair<std::string, std::string>> m_sequences;
};

} // namespace toccata
