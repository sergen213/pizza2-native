#pragma once
#include <cstdint>

namespace pc2::sim {
// The original's __ftol: towards zero. Its callers use the low 32 bits.
inline int32_t truncate(double x) { return int32_t(int64_t(x)); }
// Half away from zero. The argument is a float: callers round to it first.
inline int32_t rounded(float x) { return truncate(x >= 0 ? x + 0.5 : x - 0.5); }
inline int32_t clamp_percent(int32_t x) { return x < 0 ? 0 : x > 100 ? 100 : x; }
} // namespace pc2::sim
