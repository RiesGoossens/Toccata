#include "input/keymap.h"

#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>

namespace toccata {

KeyMap KeyMap::fromJson(const std::string& json)
{
    KeyMap map;
    try {
        static const std::set<std::string> modes = {"any", "write", "edit", "target"};
        std::set<std::pair<std::string, std::string>> seen;
        const auto file = nlohmann::json::parse(json);
        for (const auto& item : file.at("bindings")) {
            Binding b;
            b.mode = item.at("mode").get<std::string>();
            b.keys = item.at("keys").get<std::string>();
            b.command = item.at("command").get<std::string>();
            b.hint = item.value("hint", "");
            if (const auto args = item.find("args"); args != item.end()) {
                for (const auto& [name, value] : args->items())
                    b.args.set(name, value.is_string() ? value.get<std::string>() : value.dump());
            }
            if (!modes.contains(b.mode))
                throw std::runtime_error("unknown mode \"" + b.mode + "\"");
            if (!seen.insert({b.mode, b.keys}).second)
                throw std::runtime_error("\"" + b.keys + "\" is bound twice in mode \"" + b.mode + "\"");
            map.m_bindings.push_back(std::move(b));
        }
        if (const auto sequences = file.find("sequences"); sequences != file.end()) {
            for (const auto& item : *sequences) {
                map.m_sequences.push_back({item.at("mode").get<std::string>(), item.at("keys").get<std::string>(), {}, {},
                                           item.at("hint").get<std::string>()});
            }
        }
    } catch (const std::exception& e) {
        throw std::runtime_error(std::string("The key map is not valid: ") + e.what());
    }
    return map;
}

std::vector<std::pair<std::string, std::string>> KeyMap::sequenceHints(const std::string& mode) const
{
    std::vector<std::pair<std::string, std::string>> out;
    for (const Binding& b : m_sequences) {
        if (b.mode == mode)
            out.emplace_back(b.keys, b.hint);
    }
    return out;
}

const Binding* KeyMap::find(const std::string& mode, const std::string& keys) const
{
    const Binding* general = nullptr;
    for (const Binding& b : m_bindings) {
        if (b.keys != keys)
            continue;
        if (b.mode == mode)
            return &b;
        if (b.mode == "any" && mode != "target")
            general = &b;
    }
    return general;
}

bool KeyMap::isPrefix(const std::string& mode, const std::string& keys) const
{
    const std::string start = keys + " ";
    for (const Binding& b : m_bindings) {
        if ((b.mode == mode || (b.mode == "any" && mode != "target")) && b.keys.starts_with(start))
            return true;
    }
    return false;
}

} // namespace toccata
