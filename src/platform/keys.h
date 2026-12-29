#pragma once
#include <cstdint>
#include <string>

class QKeyEvent;

namespace toccata {

// What the operating system says about a key press, before it gets a key map name.
struct RawKey {
    int key = 0; // Qt::Key
    bool ctrl = false;
    bool alt = false;
    bool shift = false;
    bool keypad = false;    // Qt::KeypadModifier
    uint32_t scanCode = 0;  // 0 if unknown
    uint32_t virtualKey = 0;
};

// The key map name of a key press ("Ctrl+Up", "Num5"), or an empty string if it is not a key that
// can be bound, such as Shift alone or a dead key.
//
// Number pad keys keep their names whether Num Lock is on or off.
std::string keyNameWindows(const RawKey& raw);
std::string keyNameLinux(const RawKey& raw);

// Uses the rules of the system that the app runs on.
std::string keyName(const QKeyEvent& event);

} // namespace toccata
