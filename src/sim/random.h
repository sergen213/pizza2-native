#pragma once
#include <cstdint>

namespace pc2::sim {
// The random numbers of the original: every thread has its own sequence, which starts at 1 unless it is seeded.
class Random {
public:
    void seed(uint32_t value) { state_ = value; }
    int next();                                             // 0..32767
    // low..high, both included. The comparison with high is unsigned: a negative low with a high >= 0 can give high
    // where a negative number was drawn. The game's tables rely on the exact results, so this stays.
    uint32_t in_range(int32_t low, uint32_t high);
private:
    uint32_t state_ = 1;
};
} // namespace pc2::sim
