#pragma once
#include <cstdint>
#include <optional>
#include <string_view>
#include <SDL3/SDL_scancode.h>

namespace pc2::app {
struct WinKey { uint32_t vk, scan; bool extended; };
std::optional<WinKey> from_scancode(SDL_Scancode);
std::optional<WinKey> from_name(std::string_view); // SDL key names, e.g. "Escape", "F1", "Left"
} // namespace pc2::app
