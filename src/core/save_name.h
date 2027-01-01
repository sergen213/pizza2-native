#pragma once
#include <charconv>
#include <cstdint>
#include <string_view>
#include <strings.h>

namespace pc2 {
// Only names that the writer can reproduce with %03d identify a slot. Case does not matter on the game's filesystem.
inline int32_t save_slot(std::string_view name, bool automatic = false) {
    constexpr std::string_view suffix = ".piz";
    const std::string_view prefix = automatic ? "auto_" : "save_";
    if (name.size() < prefix.size() + 3 + suffix.size() || strncasecmp(name.data(), prefix.data(), prefix.size()) != 0
        || strncasecmp(name.data() + name.size() - suffix.size(), suffix.data(), suffix.size()) != 0) return -1;
    name.remove_prefix(prefix.size());
    name.remove_suffix(suffix.size());
    if (name.front() == '-' || (name.size() > 3 && name.front() == '0')) return -1;
    int32_t number;
    const char* const end = name.data() + name.size();
    const auto [p, error] = std::from_chars(name.data(), end, number);
    return error == std::errc{} && p == end ? number : -1;
}
} // namespace pc2
