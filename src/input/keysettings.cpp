#include "input/keysettings.h"

#include <algorithm>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace toccata {
namespace {

// Whether both can be waiting for a key at the same time.
bool modesMeet(const std::string& a, const std::string& b)
{
    return a == b || (a == "any" && takesSequences(b)) || (b == "any" && takesSequences(a));
}

} // namespace

KeySettings::KeySettings(std::vector<Preset> presets) : m_presets(std::move(presets))
{
    rebuild();
}

void KeySettings::choosePreset(const std::string& id)
{
    const auto it = std::ranges::find(m_presets, id, &Preset::id);
    if (it == m_presets.end())
        return;
    m_preset = size_t(it - m_presets.begin());
    m_changes.clear();
    rebuild();
}

std::vector<std::string> KeySettings::keysOf(int action) const
{
    return m_keys.keysOf(action);
}

std::string KeySettings::problemWith(int action, const std::string& keys)
{
    const std::string& mode = allActions()[action].mode;
    if (!isKeySequence(keys))
        return "This is not a key that Toccata can use.";
    if (keys == "Esc" || keys.starts_with("Esc ") || keys.ends_with(" Esc"))
        return "Esc always goes back, so it cannot be used for something else.";
    if (!takesSequences(mode) && keys.find(' ') != std::string::npos)
        return "This action takes a single key.";
    if (mode == "target" && keys.size() == 1 && keys[0] >= '0' && keys[0] <= '9')
        return "The digits are for the count here.";
    if (mode == "pad2" && keys.find("Num") == std::string::npos)
        return "Keypad pages use the keys of the number pad.";
    return {};
}

std::vector<Binding> KeySettings::conflicts(int action, const std::string& keys) const
{
    std::vector<Binding> out;
    const std::string& mode = allActions()[action].mode;
    for (const Binding& b : m_keys.all()) {
        if (b.action != action && modesMeet(b.what().mode, mode) && keysClash(b.keys, keys))
            out.push_back(b);
    }
    return out;
}

void KeySettings::set(int action, std::vector<std::string> keys)
{
    if (keys == presetKeys(action))
        m_changes.erase(action);
    else
        m_changes[action] = std::move(keys);
}

std::vector<Binding> KeySettings::takeAway(int action, const std::string& keys)
{
    const std::vector<Binding> taken = conflicts(action, keys);
    for (const Binding& b : taken) {
        std::vector<std::string> left = keysOf(b.action);
        std::erase(left, b.keys);
        set(b.action, left);
        rebuild();
    }
    return taken;
}

std::vector<Binding> KeySettings::assign(int action, const std::string& instead, const std::string& keys)
{
    if (isFixed(keys))
        return {};
    std::vector<Binding> taken = takeAway(action, keys);
    std::vector<std::string> now = keysOf(action);
    // The action's own keys must not clash with each other either.
    std::erase_if(now, [&](const std::string& k) { return k != instead && keysClash(k, keys); });
    const auto place = std::ranges::find(now, instead);
    if (place != now.end() && !isFixed(instead))
        *place = keys;
    else
        now.push_back(keys);
    set(action, now);
    rebuild();
    return taken;
}

std::vector<Binding> KeySettings::reset(int action)
{
    std::vector<Binding> taken;
    for (const std::string& keys : presetKeys(action)) {
        const std::vector<Binding> more = takeAway(action, keys);
        taken.insert(taken.end(), more.begin(), more.end());
    }
    m_changes.erase(action);
    rebuild();
    return taken;
}

void KeySettings::remove(int action, const std::string& keys)
{
    if (isFixed(keys))
        return;
    std::vector<std::string> left = keysOf(action);
    std::erase(left, keys);
    set(action, left);
    rebuild();
}

void KeySettings::rebuild()
{
    const KeyMap& preset = m_presets[m_preset].keys;
    std::vector<Binding> all;
    for (const auto& [action, keys] : m_changes) {
        for (const std::string& k : keys)
            all.push_back({k, action});
    }
    const size_t changed = all.size();
    // The user's own keys win over those that a new version of the preset brings.
    for (const Binding& b : preset.all()) {
        if (m_changes.contains(b.action))
            continue;
        const bool free = std::none_of(all.begin(), all.begin() + changed, [&](const Binding& own) {
            return modesMeet(own.what().mode, b.what().mode) && keysClash(own.keys, b.keys);
        });
        if (free)
            all.push_back(b);
    }
    std::ranges::stable_sort(all, {}, &Binding::action);
    m_keys = KeyMap(std::move(all), preset.sequences());
}

std::string KeySettings::toJson() const
{
    nlohmann::ordered_json file;
    file["format"] = "toccata-keys";
    file["version"] = 1;
    file["preset"] = preset();
    file["changes"] = nlohmann::ordered_json::array();
    for (const auto& [action, keys] : m_changes) {
        const Action& a = allActions()[action];
        nlohmann::ordered_json item;
        item["title"] = a.title; // only for people who read the file
        item["mode"] = a.mode;
        item["command"] = a.command;
        if (!a.args.all().empty())
            item["args"] = a.args.all();
        item["keys"] = keys;
        file["changes"].push_back(std::move(item));
    }
    return file.dump(2) + "\n";
}

int KeySettings::fromJson(const std::string& json)
{
    size_t preset = 0;
    Changes changes;
    int unknown = 0;
    try {
        const auto file = nlohmann::json::parse(json);
        if (!file.is_object() || file.value("format", "") != "toccata-keys")
            throw std::runtime_error("This is not a file with Toccata keys.");
        if (file.at("version").get<int>() > 1)
            throw std::runtime_error("The file was made by a newer version of Toccata.");
        const auto it = std::ranges::find(m_presets, file.at("preset").get<std::string>(), &Preset::id);
        if (it == m_presets.end())
            throw std::runtime_error("The file uses a preset that this version does not have.");
        preset = size_t(it - m_presets.begin());
        for (const auto& item : file.at("changes")) {
            const auto args = item.value("args", std::map<std::string, std::string>());
            const int action = findAction(item.at("mode").get<std::string>(), item.at("command").get<std::string>(), args);
            if (action < 0) {
                ++unknown;
                continue;
            }
            const Action& a = allActions()[action];
            std::vector<std::string> own;
            for (const auto& value : item.at("keys")) {
                const auto keys = value.get<std::string>();
                if (const std::string problem = isFixed(keys) && a.command == "mode.edit" ? "" : problemWith(action, keys);
                    !problem.empty())
                    throw std::runtime_error("\"" + keys + "\" for \"" + a.title + "\": " + problem);
                for (const std::string& other : own) {
                    if (keysClash(keys, other))
                        throw std::runtime_error("\"" + keys + "\" clashes with \"" + other + "\" for \"" + a.title + "\".");
                }
                for (const auto& [other, otherKeys] : changes) {
                    for (const std::string& k : otherKeys) {
                        if (modesMeet(allActions()[other].mode, a.mode) && keysClash(k, keys))
                            throw std::runtime_error("\"" + keys + "\" is used for both \"" + allActions()[other].title
                                                     + "\" and \"" + a.title + "\".");
                    }
                }
                own.push_back(keys);
            }
            if (a.command == "mode.edit" && std::ranges::find(own, "Esc") == own.end())
                own.push_back("Esc"); // the way out must stay
            changes[action] = std::move(own);
        }
    } catch (const nlohmann::json::exception&) {
        throw std::runtime_error("The file is damaged or not a file with Toccata keys.");
    }
    m_preset = preset;
    m_changes.clear();
    for (auto& [action, keys] : changes)
        set(action, std::move(keys));
    rebuild();
    return unknown;
}

} // namespace toccata
