#pragma once
#include <span>
#include "port/bind.h"
#include "port/internal.h"

namespace pc2::port {
// A native function and the original one whose place it takes. The tables are also what the comparison tests go through.
struct Replacement {
    guest::addr function;
    const char* name;
    std::array<uint8_t, 5> expected;            // the first bytes of the original
    guest::Handler handler;
    uint32_t arg_bytes;
    bool install;                               // false: tiny and called all the time, so original code keeps its own
};
template <auto Fn> constexpr Replacement native(guest::addr function, const char* name, std::array<uint8_t, 5> expected, bool install = true) {
    return {function, name, expected, detail::Bound<Fn>::handle, detail::Bound<Fn>::bytes, install};
}
inline void install(std::span<const Replacement> functions) {
    for (const Replacement& f : functions) if (f.install) replace(f.function, f.name, f.expected, f.handler, f.arg_bytes);
}
std::span<const Replacement> company_functions();
} // namespace pc2::port
