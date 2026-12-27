#pragma once
// Puts member functions of src/sim classes behind the original's functions: this in ecx, arguments on the stack.
#include <bit>
#include <tuple>
#include <type_traits>
#include "runtime/guest.h"
#include "runtime/heap_check.h"
#include "runtime/internal.h"

namespace pc2::port {
// Floating point results travel in the x87 register st(0). Neither side of the switch between original and native code touches it.
inline void give_float(double v) { asm volatile("fldl %0" : : "m"(v)); }
inline double take_float() { double v; asm volatile("fstpl %0" : "=m"(v)); return v; }  // directly after guest::call or thiscall
inline uint32_t bits(float v) { return std::bit_cast<uint32_t>(v); }

// Memory on the original's stack, for results that original code writes through pointers. Only within a handler.
class StackMemory {
public:
    explicit StackMemory(uint32_t bytes) : regs_(*guest::current()->call), saved_(regs_.esp) {
        regs_.esp = (saved_ - 8 - bytes) & ~15u;
        end_ = regs_.esp + bytes;
        guest::heap_check::close(end_, saved_ - end_);
    }
    ~StackMemory() {
        guest::heap_check::open(end_, saved_ - end_);
        regs_.esp = saved_;
    }
    StackMemory(const StackMemory&) = delete;
    StackMemory& operator=(const StackMemory&) = delete;
    guest::addr at(uint32_t offset = 0) const { return regs_.esp + offset; }
private:
    guest::Regs& regs_;         // calls into original code begin below esp
    const uint32_t saved_;
    guest::addr end_;
};

namespace detail {
template <class T> struct Argument {
    static constexpr uint32_t bytes = std::is_reference_v<T> || std::is_pointer_v<T> ? 4 : (sizeof(std::conditional_t<std::is_reference_v<T>, int,
                              T>) + 3) / 4 * 4;
    static decltype(auto) take(const uint32_t*& a) {
        const uint32_t* const at = a;
        a += bytes / 4;
        if constexpr (std::is_reference_v<T>) return guest::ref<std::remove_reference_t<T>>(*at);
        else if constexpr (std::is_pointer_v<T>) return reinterpret_cast<T>(uintptr_t(*at));
        else if constexpr (std::is_same_v<T, bool>) return uint8_t(*at) != 0;
        else { T v; std::memcpy(static_cast<void*>(&v), at, sizeof v); return v; }
    }
};
template <class R> void give(guest::Call& c, R&& v) {
    using T = std::remove_reference_t<R>;
    if constexpr (std::is_floating_point_v<T>) give_float(v);
    else if constexpr (std::is_pointer_v<T>) c.r.eax = guest::to_guest(v);
    else c.r.eax = uint32_t(v);
}
template <class R, class... A, class Function> void run(guest::Call& c, Function function) {
    [[maybe_unused]] const uint32_t* a = c.args;
    const std::tuple<A...> args{Argument<A>::take(a)...};   // braces: from left to right
    if constexpr (std::is_void_v<R>) std::apply(function, args);
    else give(c, std::apply(function, args));
}
template <auto Fn> struct Bound;
template <class R, class T, class... A, R (T::*Fn)(A...)> struct Bound<Fn> {
    static constexpr uint32_t bytes = (0 + ... + Argument<A>::bytes);
    static void handle(guest::Call& c) {
        T& self = guest::ref<T>(c.r.ecx);
        run<R, A...>(c, [&self](A... args) -> R { return (self.*Fn)(static_cast<A>(args)...); });
    }
};
template <class R, class... A, R (*Fn)(A...)> struct Bound<Fn> {  // ecx is not used
    static constexpr uint32_t bytes = (0 + ... + Argument<A>::bytes);
    static void handle(guest::Call& c) { run<R, A...>(c, [](A... args) -> R { return Fn(static_cast<A>(args)...); }); }
};
} // namespace detail
} // namespace pc2::port
