#pragma once
// What the files of src/port share.
#include <array>
#include <vector>
#include "runtime/guest.h"

namespace pc2::port {
struct Installed { guest::addr function; const char* name; uint32_t arg_bytes; };
inline std::vector<Installed>& installed() { static std::vector<Installed>& all = *new std::vector<Installed>; return all; } // for tests

inline void replace(guest::addr function, const char* name, std::array<uint8_t, 5> expected, guest::Handler handler, uint32_t arg_bytes) {
    if (guest::replace_function(function, name, expected, handler, arg_bytes)) installed().push_back({function, name, arg_bytes});
}
} // namespace pc2::port
