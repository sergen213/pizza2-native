// The random numbers of the game. Their order is part of its behaviour.
#include "sim/random.h"

namespace pc2::sim {
int Random::next() {
    state_ = state_ * 214013 + 2531011;
    return int(state_ >> 16 & 0x7fff);
}
uint32_t Random::in_range(int32_t low, uint32_t high) {
    const uint32_t count = high - uint32_t(low) + 1;
    const uint32_t value = uint32_t(next()) * count / 32767 + uint32_t(low);
    return value > high ? high : value;
}
} // namespace pc2::sim
