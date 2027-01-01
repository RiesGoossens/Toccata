#pragma once
#include "model/score.h"

#include <array>
#include <utility>

// Names that the MusicXML reader and writer share.

namespace toccata::musicxml {

inline constexpr const char* valueNames[] = {"whole", "half", "quarter", "eighth", "16th", "32nd", "64th"};

// The names are about the sign: MusicXML's mordent has the stroke, and its inverted one is the short trill.
inline constexpr std::pair<Articulation, const char*> ornamentNames[] = {{Trill, "trill-mark"}, {Turn, "turn"}, {InvertedTurn, "inverted-turn"},
    {Mordent, "mordent"}, {ShortTrill, "inverted-mordent"}};

inline constexpr std::pair<Articulation, const char*> technicalNames[] = {{DownBow, "down-bow"}, {UpBow, "up-bow"}, {Harmonic, "harmonic"},
    {Stopped, "stopped"}, {SnapPizzicato, "snap-pizzicato"}};

// What follows the root in a chord symbol, and its name in MusicXML. The first of a name is the usual one.
inline constexpr std::pair<const char*, const char*> chordKinds[] = {
    {"", "major"}, {"m", "minor"}, {"min", "minor"}, {"-", "minor"}, {"7", "dominant"}, {"maj7", "major-seventh"},
    {"M7", "major-seventh"}, {"m7", "minor-seventh"}, {"min7", "minor-seventh"}, {"-7", "minor-seventh"},
    {"dim", "diminished"}, {"aug", "augmented"}, {"+", "augmented"}, {"dim7", "diminished-seventh"},
    {"m7b5", "half-diminished"}, {"aug7", "augmented-seventh"}, {"+7", "augmented-seventh"}, {"mmaj7", "major-minor"},
    {"6", "major-sixth"}, {"m6", "minor-sixth"}, {"9", "dominant-ninth"}, {"maj9", "major-ninth"}, {"m9", "minor-ninth"},
    {"11", "dominant-11th"}, {"maj11", "major-11th"}, {"m11", "minor-11th"}, {"13", "dominant-13th"},
    {"maj13", "major-13th"}, {"m13", "minor-13th"}, {"sus2", "suspended-second"}, {"sus4", "suspended-fourth"},
    {"sus", "suspended-fourth"}, {"5", "power"}};

} // namespace toccata::musicxml
