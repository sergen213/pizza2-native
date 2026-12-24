#pragma once
#include <array>
#include <cstring>
#include <vector>
#include "runtime/guest.h"

namespace pc2::port {
struct Installed { guest::addr function; const char* name; uint32_t arg_bytes; };
inline std::vector<Installed>& installed() { static std::vector<Installed>& all = *new std::vector<Installed>; return all; } // for tests

// Replaces a function for good. Unlike guest::hook this also works where the function begins with a relative call.
inline void replace(guest::addr function, const char* name, std::array<uint8_t, 5> expected, guest::Handler handler, uint32_t arg_bytes) {
    const uint32_t distance = guest::make_thunk(name, handler, arg_bytes) - (function + 5);
    std::array<uint8_t, 5> jump{0xe9};
    std::memcpy(&jump[1], &distance, 4);
    guest::patch(function, expected, jump);
    installed().push_back({function, name, arg_bytes});
}
} // namespace pc2::port
