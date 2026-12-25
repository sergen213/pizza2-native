#pragma once
#include <array>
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
namespace detail {
template <auto Fn> struct WithSelf;
template <class R, class T, class... A, R (*Fn)(T&, A...)> struct WithSelf<Fn> {
    static constexpr uint32_t bytes = (0 + ... + Argument<A>::bytes);
    static void handle(guest::Call& c) { T& self = guest::ref<T>(c.r.ecx); run<R, A...>(c, [&self](A... a) -> R { return Fn(self, static_cast<A>(a)...); }); }
};
} // namespace detail
// Fn takes the object as its first argument.
template <auto Fn> constexpr Replacement method(guest::addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, detail::WithSelf<Fn>::handle, detail::WithSelf<Fn>::bytes, true};
}
// The caller takes the arguments off the stack: most functions of the original without an object (cdecl).
template <auto Fn> constexpr Replacement plain(guest::addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, detail::Bound<Fn>::handle, 0, true};
}
inline void install(std::span<const Replacement> functions) {
    for (const Replacement& f : functions) if (f.install || !guest::has_program()) replace(f.function, f.name, f.expected, f.handler, f.arg_bytes);
}
} // namespace pc2::port
