#include "hal/esp32/ble_hid_keymap.h"

namespace eink::esp32 {

hal::InputEvent hidUsageToEvent(uint8_t usage, uint8_t modifiers) {
    hal::InputEvent ev;
    if (usage == 0) return ev;

    bool ctrl = (modifiers & 0x11) != 0;
    bool shift = (modifiers & 0x22) != 0;
    bool alt = (modifiers & 0x44) != 0;

    ev.type = hal::EventType::KeyPress;
    ev.mods = {shift, ctrl, alt};

    // Letters a..z (HID 0x04..0x1D)
    if (usage >= 0x04 && usage <= 0x1D) {
        char base = static_cast<char>('a' + (usage - 0x04));
        if (shift && !ctrl) base = static_cast<char>('A' + (usage - 0x04));
        ev.key = hal::KeyCode::Character;
        ev.utf8 = std::string(1, base);
        return ev;
    }

    // Digits 1..9, 0 (HID 0x1E..0x27)
    static const char kNumNormal[10] = {'1','2','3','4','5','6','7','8','9','0'};
    static const char kNumShift[10]  = {'!','@','#','$','%','^','&','*','(',')'};
    if (usage >= 0x1E && usage <= 0x27) {
        int idx = usage - 0x1E;
        ev.key = hal::KeyCode::Character;
        ev.utf8 = std::string(1, shift ? kNumShift[idx] : kNumNormal[idx]);
        return ev;
    }

    switch (usage) {
        case 0x28: ev.key = hal::KeyCode::Enter; return ev;
        case 0x29: ev.key = hal::KeyCode::Escape; return ev;
        case 0x2A: ev.key = hal::KeyCode::Backspace; return ev;
        case 0x2B: ev.key = hal::KeyCode::Tab; return ev;
        case 0x2C:
            if (ctrl || alt) {
                ev.key = hal::KeyCode::Space;
            } else {
                ev.key = hal::KeyCode::Character;
                ev.utf8 = " ";
            }
            return ev;
        case 0x2D: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "_" : "-"; return ev;
        case 0x2E: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "+" : "="; return ev;
        case 0x2F: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "{" : "["; return ev;
        case 0x30: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "}" : "]"; return ev;
        case 0x31: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "|" : "\\"; return ev;
        case 0x33: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? ":" : ";"; return ev;
        case 0x34: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "\"" : "'"; return ev;
        case 0x35: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "~" : "`"; return ev;
        case 0x36: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "<" : ","; return ev;
        case 0x37: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? ">" : "."; return ev;
        case 0x38: ev.key = hal::KeyCode::Character; ev.utf8 = shift ? "?" : "/"; return ev;
        case 0x4A: ev.key = hal::KeyCode::Home; return ev;
        case 0x4B: ev.key = hal::KeyCode::PageUp; return ev;
        case 0x4C: ev.key = hal::KeyCode::Delete; return ev;
        case 0x4D: ev.key = hal::KeyCode::End; return ev;
        case 0x4E: ev.key = hal::KeyCode::PageDown; return ev;
        case 0x4F: ev.key = hal::KeyCode::Right; return ev;
        case 0x50: ev.key = hal::KeyCode::Left; return ev;
        case 0x51: ev.key = hal::KeyCode::Down; return ev;
        case 0x52: ev.key = hal::KeyCode::Up; return ev;
        default:
            ev.type = hal::EventType::None;
            return ev;
    }
}

}  // namespace eink::esp32
