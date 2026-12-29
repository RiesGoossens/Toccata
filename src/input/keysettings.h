#pragma once
#include "input/keymap.h"

#include <map>

namespace toccata {

// A ready-made key map.
struct Preset {
    std::string id;
    std::string title;
    KeyMap keys;
};

// The user's keys: a preset plus what they changed. Only the changes are saved, so that keys for new
// features still arrive with a new version. No two keys in one mode ever clash.
class KeySettings {
public:
    explicit KeySettings(std::vector<Preset> presets); // the first is the default

    const KeyMap& keys() const { return m_keys; }
    const std::vector<Preset>& presets() const { return m_presets; }
    const std::string& preset() const { return m_presets[m_preset].id; }
    // Starts over from a preset, without the user's changes.
    void choosePreset(const std::string& id);

    std::vector<std::string> keysOf(int action) const;
    bool isChanged(int action) const { return m_changes.contains(action); }
    bool hasChanges() const { return !m_changes.empty(); }
    // Esc always leads out, so it stays where it is.
    static bool isFixed(const std::string& keys) { return keys == "Esc"; }

    // Why the action cannot have these keys, or an empty string.
    static std::string problemWith(int action, const std::string& keys);
    // The other bindings that would stop working.
    std::vector<Binding> conflicts(int action, const std::string& keys) const;

    // These take keys away from other actions where they clash, and return those.
    // `instead` is one of the action's keys that the new ones replace; empty to add them.
    std::vector<Binding> assign(int action, const std::string& instead, const std::string& keys);
    std::vector<Binding> reset(int action); // back to the preset
    void remove(int action, const std::string& keys);

    // The settings file. fromJson leaves everything as it was if it throws std::runtime_error.
    std::string toJson() const;
    // Returns how many changes it left out because this version does not know the action.
    int fromJson(const std::string& json);

private:
    using Changes = std::map<int, std::vector<std::string>>;
    std::vector<std::string> presetKeys(int action) const { return m_presets[m_preset].keys.keysOf(action); }
    void set(int action, std::vector<std::string> keys);
    std::vector<Binding> takeAway(int action, const std::string& keys);
    void rebuild();

    std::vector<Preset> m_presets;
    size_t m_preset = 0;
    Changes m_changes; // all keys of each action that differs from the preset
    KeyMap m_keys;
};

} // namespace toccata
