#pragma once
#include "model/score.h"

#include <stdexcept>
#include <string_view>

// The .toccata file format: JSON text with a version number, one bar per line.

namespace toccata {

// The message is written for the user.
class FileError : public std::runtime_error {
    using std::runtime_error::runtime_error;
};

std::string writeScore(const Score& score);

// Checks everything, so that a damaged file cannot produce a broken score. Throws FileError.
Score readScore(std::string_view text);

} // namespace toccata
