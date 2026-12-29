#pragma once
#include "commands/commands.h"

#include <string>
#include <vector>

namespace toccata {

// Something a key can be bound to: a command with its arguments, in one mode.
struct Action {
    // "any" (write and edit), "write", "edit", "target" (after R, S or T, waiting for what to act on)
    // or "pad2" (number pad keys while the Keypad shows its second page).
    std::string mode;
    std::string command;
    Args args;
    std::string title;      // for the palette, the key settings and the cheat sheet
    std::string hint = {};  // short label for the hint bar; empty to leave it out
    std::string words = {}; // other names to find it by
};

// Every action, in the order in which they are shown.
const std::vector<Action>& allActions();
// Its place in that list, or -1.
int findAction(const std::string& mode, const std::string& command, const Args& args);

std::string modeTitle(const std::string& mode);
// The second page of the Keypad and the target of an action take single keys only.
bool takesSequences(const std::string& mode);

// How well a search text fits, from 0. Nothing if it does not. Every word typed must match the
// start of a word, or be in one.
std::optional<int> searchScore(const Action& action, const std::string& text);

} // namespace toccata
