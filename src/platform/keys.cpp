#include "platform/keys.h"

#include <QKeyEvent>

namespace toccata {
namespace {

std::string withModifiers(const RawKey& raw, const std::string& name, bool useShift)
{
    if (name.empty())
        return {};
    std::string out;
    if (raw.ctrl)
        out += "Ctrl+";
    if (raw.alt)
        out += "Alt+";
    if (raw.shift && useShift)
        out += "Shift+";
    return out + name;
}

std::string mainKeyName(const RawKey& raw)
{
    const int key = raw.key;
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return withModifiers(raw, std::string(1, char('A' + key - Qt::Key_A)), true);
    switch (key) {
    case Qt::Key_Space: return withModifiers(raw, "Space", true);
    case Qt::Key_Escape: return withModifiers(raw, "Esc", true);
    case Qt::Key_Return:
    case Qt::Key_Enter: return withModifiers(raw, "Enter", true);
    case Qt::Key_Left: return withModifiers(raw, "Left", true);
    case Qt::Key_Right: return withModifiers(raw, "Right", true);
    case Qt::Key_Up: return withModifiers(raw, "Up", true);
    case Qt::Key_Down: return withModifiers(raw, "Down", true);
    case Qt::Key_Tab: return withModifiers(raw, "Tab", true);
    case Qt::Key_Backtab: return withModifiers(raw, "Tab", true);
    case Qt::Key_Home: return withModifiers(raw, "Home", true);
    case Qt::Key_End: return withModifiers(raw, "End", true);
    case Qt::Key_PageUp: return withModifiers(raw, "PageUp", true);
    case Qt::Key_PageDown: return withModifiers(raw, "PageDown", true);
    case Qt::Key_Insert: return withModifiers(raw, "Insert", true);
    case Qt::Key_Delete: return withModifiers(raw, "Delete", true);
    case Qt::Key_Backspace: return withModifiers(raw, "Backspace", true);
    default: break;
    }
    if (key >= Qt::Key_F1 && key <= Qt::Key_F12)
        return withModifiers(raw, "F" + std::to_string(key - Qt::Key_F1 + 1), true);
    // Digits and symbols go by the character, because layouts differ in which ones need Shift.
    if (key > 0x20 && key < 0x7f)
        return withModifiers(raw, std::string(1, char(key)), false);
    return {};
}

} // namespace

std::string keyNameWindows(const RawKey& raw)
{
    // With Num Lock off, or with Shift held, Windows reports number pad keys as arrows, Home and
    // so on. The scan code still tells them apart: the separate arrow keys have the extended bit.
    const bool extended = (raw.scanCode & 0xff00) != 0;
    const uint32_t scan = raw.scanCode & 0xff;
    const char* name = nullptr;
    if (!extended) {
        switch (scan) {
        case 0x52: name = "Num0"; break;
        case 0x4f: name = "Num1"; break;
        case 0x50: name = "Num2"; break;
        case 0x51: name = "Num3"; break;
        case 0x4b: name = "Num4"; break;
        case 0x4c: name = "Num5"; break;
        case 0x4d: name = "Num6"; break;
        case 0x47: name = "Num7"; break;
        case 0x48: name = "Num8"; break;
        case 0x49: name = "Num9"; break;
        case 0x53: name = "Num."; break;
        case 0x4e: name = "Num+"; break;
        case 0x4a: name = "Num-"; break;
        case 0x37: name = "Num*"; break;
        default: break;
        }
    } else if (scan == 0x1c) {
        name = "NumEnter";
    } else if (scan == 0x35) {
        name = "Num/";
    }
    if (name)
        return withModifiers(raw, name, false);

    // After a dead key such as ' the next letter can arrive as an accented character. The virtual
    // key is still the letter that was pressed.
    if (raw.key >= 0x80 && raw.key < 0x01000000 && raw.virtualKey >= 'A' && raw.virtualKey <= 'Z') {
        RawKey letter = raw;
        letter.key = int(raw.virtualKey);
        return mainKeyName(letter);
    }
    return mainKeyName(raw);
}

std::string keyNameLinux(const RawKey& raw)
{
    if (!raw.keypad)
        return mainKeyName(raw);
    const char* name = nullptr;
    switch (raw.key) {
    case Qt::Key_0: case Qt::Key_Insert: name = "Num0"; break;
    case Qt::Key_1: case Qt::Key_End: name = "Num1"; break;
    case Qt::Key_2: case Qt::Key_Down: name = "Num2"; break;
    case Qt::Key_3: case Qt::Key_PageDown: name = "Num3"; break;
    case Qt::Key_4: case Qt::Key_Left: name = "Num4"; break;
    case Qt::Key_5: case Qt::Key_Clear: name = "Num5"; break;
    case Qt::Key_6: case Qt::Key_Right: name = "Num6"; break;
    case Qt::Key_7: case Qt::Key_Home: name = "Num7"; break;
    case Qt::Key_8: case Qt::Key_Up: name = "Num8"; break;
    case Qt::Key_9: case Qt::Key_PageUp: name = "Num9"; break;
    case Qt::Key_Period: case Qt::Key_Comma: case Qt::Key_Delete: name = "Num."; break;
    case Qt::Key_Plus: name = "Num+"; break;
    case Qt::Key_Minus: name = "Num-"; break;
    case Qt::Key_Asterisk: name = "Num*"; break;
    case Qt::Key_Slash: name = "Num/"; break;
    case Qt::Key_Enter: case Qt::Key_Return: name = "NumEnter"; break;
    default: return mainKeyName(raw);
    }
    return withModifiers(raw, name, false);
}

std::string keyName(const QKeyEvent& event)
{
    const Qt::KeyboardModifiers mods = event.modifiers();
    const RawKey raw{event.key(),
                     mods.testFlag(Qt::ControlModifier),
                     mods.testFlag(Qt::AltModifier),
                     mods.testFlag(Qt::ShiftModifier),
                     mods.testFlag(Qt::KeypadModifier),
                     event.nativeScanCode(),
                     event.nativeVirtualKey()};
#ifdef Q_OS_WIN
    // Simulated key presses, as in tests, carry no scan code.
    if (raw.scanCode != 0)
        return keyNameWindows(raw);
#endif
    return keyNameLinux(raw);
}

} // namespace toccata
