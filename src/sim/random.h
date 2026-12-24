#pragma once
#include <cstdint>

namespace pc2::sim {
// The random numbers of the original: every thread has its own sequence, which starts at 1 unless it is seeded.
class Random {
public:
    static constexpr uint32_t kFirstState = 1;
    explicit Random(uint32_t& state) : state_(state) {}
    int next();                                             // 0..32767
    // low..high, both included. The comparison with high is unsigned: a negative low with a high >= 0 can give high
    // where a negative number was drawn. The game's tables rely on the exact results, so this stays.
    uint32_t in_range(int32_t low, uint32_t high);
private:
    uint32_t& state_;
};
} // namespace pc2::sim
