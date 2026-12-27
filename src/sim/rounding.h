#pragma once
#include <cstdint>
#include <emmintrin.h>

namespace pc2::sim {
// The original's __ftol: towards zero. Its callers use the low 32 bits, which are 0 for what is no number (the crossing with a path that is vertical)
// or does not fit into 64 bits. The instruction does the same; a conversion in C++ is undefined there.
inline int32_t truncate(double x) { return int32_t(_mm_cvttsd_si64(_mm_set_sd(x))); }
// Half away from zero. The argument is a float: callers round to it first.
inline int32_t rounded(float x) { return truncate(x >= 0 ? x + 0.5 : x - 0.5); }
inline int32_t clamp_percent(int32_t x) { return x < 0 ? 0 : x > 100 ? 100 : x; }
constexpr int32_t half_as_much_again(int32_t x) { return x * 15 / 10; }  // what a price becomes when a mission makes things dearer
} // namespace pc2::sim
