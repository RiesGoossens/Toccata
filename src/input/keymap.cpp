#include "input/keymap.h"

#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <stdexcept>

namespace toccata {
namespace {

bool appliesIn(const std::string& bindingMode, const std::string& mode)
{
    return bindingMode == mode || (bindingMode == "any" && (mode == "write" || mode == "edit"));
}

} // namespace

bool isKeyName(const std::string& key)
{
    std::string rest = key;
    bool shift = false;
    for (const char* modifier : {"Ctrl+", "Alt+", "Shift+"}) { // always in this order
        if (rest.starts_with(modifier) && rest.size() > std::string(modifier).size()) {
            rest = rest.substr(std::string(modifier).size());
            shift = std::string(modifier) == "Shift+";
        }
    }
    static const std::set<std::string> named = {"Space", "Esc", "Enter", "Left", "Right", "Up", "Down", "Home", "End",
                                                "PageUp", "PageDown", "Insert", "Delete", "Backspace", "Tab"};
    if (named.contains(rest))
        return true;
    if (rest.size() == 1)
        return (rest[0] >= 'A' && rest[0] <= 'Z')
            || (!shift && rest[0] > ' ' && rest[0] < 0x7f && !(rest[0] >= 'a' && rest[0] <= 'z'));
    if (rest[0] == 'F') {
        static const std::set<std::string> numbers = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12"};
        return numbers.contains(rest.substr(1));
    }
    if (!rest.starts_with("Num") || shift)
        return false;
    const std::string pad = rest.substr(3);
    return pad == "Enter" || (pad.size() == 1 && std::string("0123456789.+-*/").find(pad) != std::string::npos);
}

bool isKeySequence(const std::string& keys)
{
    std::stringstream in(keys);
    std::string joined;
    for (std::string key; in >> key;) {
        if (!isKeyName(key))
            return false;
        joined += (joined.empty() ? "" : " ") + key;
    }
    return !joined.empty() && joined == keys;
}

bool keysClash(const std::string& a, const std::string& b)
{
    return a == b || a.starts_with(b + " ") || b.starts_with(a + " ");
}

std::string keysForDisplay(const std::string& keys)
{
    static const std::pair<std::string, std::string> names[] = {
        {"Left", "\u2190"}, {"Right", "\u2192"}, {"Up", "\u2191"}, {"Down", "\u2193"}, {"PageUp", "Page up"}, {"PageDown", "Page down"}};
    std::stringstream in(keys);
    std::string out;
    for (std::string key; in >> key;) {
        const size_t plus = key.size() > 1 ? key.rfind('+', key.size() - 2) : std::string::npos;
        const size_t start = plus == std::string::npos ? 0 : plus + 1;
        std::string name = key.substr(start);
        if (name.starts_with("Num"))
            name.insert(3, " ");
        for (const auto& [from, to] : names) {
            if (name == from) {
                name = to;
                break;
            }
        }
        out += (out.empty() ? "" : " ") + key.substr(0, start) + name;
    }
    return out;
}

KeyMap KeyMap::fromJson(const std::string& json)
{
    KeyMap map;
    try {
        std::set<std::pair<std::string, std::string>> seen;
        const auto file = nlohmann::json::parse(json);
        for (const auto& item : file.at("bindings")) {
            const auto mode = item.at("mode").get<std::string>();
            const auto keys = item.at("keys").get<std::string>();
            const auto command = item.at("command").get<std::string>();
            Args args;
            if (const auto found = item.find("args"); found != item.end()) {
                for (const auto& [name, value] : found->items())
                    args.set(name, value.is_string() ? value.get<std::string>() : value.dump());
            }
            const int action = findAction(mode, command, args);
            if (action < 0)
                throw std::runtime_error("there is no action \"" + command + "\" like this in mode \"" + mode + "\"");
            if (!isKeySequence(keys))
                throw std::runtime_error("\"" + keys + "\" is not a key");
            if (!seen.insert({mode, keys}).second)
                throw std::runtime_error("\"" + keys + "\" is bound twice in mode \"" + mode + "\"");
            map.m_bindings.push_back({keys, action});
        }
        if (const auto sequences = file.find("sequences"); sequences != file.end()) {
            for (const auto& item : *sequences)
                map.m_sequences.emplace_back(item.at("keys").get<std::string>(), item.at("hint").get<std::string>());
        }
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("The key map is not valid: ") + e.what());
    }
    return map;
}

std::string KeyMap::sequenceLabel(const std::string& keys) const
{
    for (const auto& [start, label] : m_sequences) {
        if (start == keys)
            return label;
    }
    return "More";
}

const Binding* KeyMap::find(const std::string& mode, const std::string& keys) const
{
    const Binding* general = nullptr;
    for (const Binding& b : m_bindings) {
        if (b.keys != keys || !appliesIn(b.what().mode, mode))
            continue;
        if (b.what().mode == mode)
            return &b;
        general = &b;
    }
    return general;
}

bool KeyMap::isPrefix(const std::string& mode, const std::string& keys) const
{
    const std::string start = keys + " ";
    for (const Binding& b : m_bindings) {
        if (appliesIn(b.what().mode, mode) && b.keys.starts_with(start))
            return true;
    }
    return false;
}

std::vector<std::string> KeyMap::keysOf(int action) const
{
    std::vector<std::string> out;
    for (const Binding& b : m_bindings) {
        if (b.action == action)
            out.push_back(b.keys);
    }
    return out;
}

} // namespace toccata
