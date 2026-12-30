#pragma once
#include "files/scorefile.h"
#include "model/score.h"

#include <string>
#include <string_view>
#include <vector>

// MusicXML, which other notation programs read and write.

namespace toccata {

std::string writeMusicXml(const Score& score);

struct Imported {
    Score score;
    // What could not be taken over, in sentences for the user.
    std::vector<std::string> problems;
};

// Reads the text form (.musicxml, .xml) and the compressed one (.mxl). Throws FileError.
Imported readMusicXml(std::string_view data);

// The one file with music inside a .mxl. Throws FileError.
std::string unpackMxl(std::string_view data);

} // namespace toccata
