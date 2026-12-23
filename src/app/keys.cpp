#include "app/keys.h"
#include <SDL3/SDL_keyboard.h>
#include <string>

namespace pc2::app {
std::optional<WinKey> from_scancode(SDL_Scancode s) {
    // Letters and digits follow the layout, so shortcuts match the printed key.
    if ((s >= SDL_SCANCODE_A && s <= SDL_SCANCODE_0)) {
        static constexpr uint8_t set1[] = {0x1e, 0x30, 0x2e, 0x20, 0x12, 0x21, 0x22, 0x23, 0x17, 0x24, 0x25, 0x26, 0x32, 0x31, 0x18, 0x19, 0x10, 0x13, 0x1f, 0x14, 0x16, 0x2f, 0x11, 0x2d, 0x15, 0x2c, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
        const uint32_t scan = set1[s - SDL_SCANCODE_A];
        const SDL_Keycode k = SDL_GetKeyFromScancode(s, SDL_KMOD_NONE, false);
        if (k >= 'a' && k <= 'z') return WinKey{uint32_t(k - 32), scan, false};
        if (k >= '0' && k <= '9') return WinKey{uint32_t(k), scan, false};
        return WinKey{s >= SDL_SCANCODE_1 ? uint32_t(s == SDL_SCANCODE_0 ? '0' : '1' + (s - SDL_SCANCODE_1)) : uint32_t('A' + (s - SDL_SCANCODE_A)), scan, false};
    }
    if (s >= SDL_SCANCODE_F1 && s <= SDL_SCANCODE_F10) return WinKey{uint32_t(0x70 + s - SDL_SCANCODE_F1), uint32_t(0x3b + s - SDL_SCANCODE_F1), false};
    switch (s) {
    case SDL_SCANCODE_F11: return WinKey{0x7a, 0x57, false};
    case SDL_SCANCODE_F12: return WinKey{0x7b, 0x58, false};
    case SDL_SCANCODE_RETURN: return WinKey{13, 0x1c, false};
    case SDL_SCANCODE_KP_ENTER: return WinKey{13, 0x1c, true};
    case SDL_SCANCODE_ESCAPE: return WinKey{27, 1, false};
    case SDL_SCANCODE_BACKSPACE: return WinKey{8, 0x0e, false};
    case SDL_SCANCODE_TAB: return WinKey{9, 0x0f, false};
    case SDL_SCANCODE_SPACE: return WinKey{32, 0x39, false};
    case SDL_SCANCODE_LEFT: return WinKey{0x25, 0x4b, true};
    case SDL_SCANCODE_UP: return WinKey{0x26, 0x48, true};
    case SDL_SCANCODE_RIGHT: return WinKey{0x27, 0x4d, true};
    case SDL_SCANCODE_DOWN: return WinKey{0x28, 0x50, true};
    case SDL_SCANCODE_HOME: return WinKey{0x24, 0x47, true};
    case SDL_SCANCODE_END: return WinKey{0x23, 0x4f, true};
    case SDL_SCANCODE_PAGEUP: return WinKey{0x21, 0x49, true};
    case SDL_SCANCODE_PAGEDOWN: return WinKey{0x22, 0x51, true};
    case SDL_SCANCODE_INSERT: return WinKey{0x2d, 0x52, true};
    case SDL_SCANCODE_DELETE: return WinKey{0x2e, 0x53, true};
    case SDL_SCANCODE_LSHIFT: return WinKey{0x10, 0x2a, false};
    case SDL_SCANCODE_RSHIFT: return WinKey{0x10, 0x36, false};
    case SDL_SCANCODE_LCTRL: return WinKey{0x11, 0x1d, false};
    case SDL_SCANCODE_RCTRL: return WinKey{0x11, 0x1d, true};
    case SDL_SCANCODE_LALT: return WinKey{0x12, 0x38, false};
    case SDL_SCANCODE_KP_PLUS: return WinKey{0x6b, 0x4e, false};
    case SDL_SCANCODE_KP_MINUS: return WinKey{0x6d, 0x4a, false};
    case SDL_SCANCODE_KP_MULTIPLY: return WinKey{0x6a, 0x37, false};
    case SDL_SCANCODE_KP_DIVIDE: return WinKey{0x6f, 0x35, true};
    case SDL_SCANCODE_PAUSE: return WinKey{0x13, 0x45, false};
    case SDL_SCANCODE_MINUS: return WinKey{0xbd, 0x0c, false};
    case SDL_SCANCODE_EQUALS: return WinKey{0xbb, 0x0d, false};
    case SDL_SCANCODE_COMMA: return WinKey{0xbc, 0x33, false};
    case SDL_SCANCODE_PERIOD: return WinKey{0xbe, 0x34, false};
    default: break;
    }
    if (s >= SDL_SCANCODE_KP_1 && s <= SDL_SCANCODE_KP_0) return WinKey{s == SDL_SCANCODE_KP_0 ? 0x60u : uint32_t(0x61 + s - SDL_SCANCODE_KP_1), 0, false};
    return std::nullopt;
}
std::optional<WinKey> from_name(std::string_view n) {
    // X11 names used by the reference paths.
    if (n == "Control_L" || n == "Ctrl") n = "Left Ctrl";
    else if (n == "Alt_L" || n == "Alt") n = "Left Alt";
    else if (n == "Shift_L" || n == "Shift") n = "Left Shift";
    const SDL_Scancode s = SDL_GetScancodeFromName(std::string(n).c_str());
    return s == SDL_SCANCODE_UNKNOWN ? std::nullopt : from_scancode(s);
}
} // namespace pc2::app
