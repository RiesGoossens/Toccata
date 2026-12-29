#pragma once
#include "model/score.h"

namespace toccata {

// Every instrument that a score can have, in score order.
const std::vector<Instrument>& allInstruments();

// Instruments whose name matches the text, best match first. Everything if the text is empty.
std::vector<Instrument> findInstruments(const std::string& text);

const Instrument* instrumentById(const std::string& id);

} // namespace toccata
