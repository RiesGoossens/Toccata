#pragma once
#include "model/score.h"

// Repeat signs, endings and signs such as D.C. al Fine: what they say and in which order the bars sound.

namespace toccata {

// The bars in the order in which they are played. After D.C. or D.S. nothing is repeated again and
// only the last ending is played. Wrong signs cannot make this endless.
std::vector<int> playOrder(const Score& score);

// The bars from the first up to the last that share an ending with `bar`, which has one.
std::pair<int, int> barsOfEnding(const Score& score, int bar);

constexpr int mostEndings = 9;
// Endings from "1", "1, 2" or "1-3". Empty text means none; nullopt if it is something else.
std::optional<unsigned> endingsFromText(const std::string& text);
std::string endingsText(unsigned endings); // "1, 2"

std::string jumpText(Jump jump);  // "D.S. al Coda"
std::string signText(Sign sign);  // "To Coda", and names for the two that are symbols

} // namespace toccata
