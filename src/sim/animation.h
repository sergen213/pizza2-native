#pragma once
#include "sim/object.h"

namespace pc2::sim {
// The state of one figure or object that is animated with a set.
struct Animation {
    static constexpr int32_t kFree = -1;
    int32_t sequence;                           // kFree: this place is not used
    uint32_t next_step;                         // game time in ms
    double x, y;
    double target_x, target_y;
    double speed;
    int16_t steps_left;
    int16_t frame;
    int16_t segment, repeat;
    int8_t direction;
    uint8_t reserved_39;
    uint16_t interval_ms;
    uint8_t timed;
    uint8_t one_segment;
    uint8_t running;
    uint8_t reserved_3f[9];
};
static_assert(sizeof(Animation) == 0x48);

// An animation file and everything that is animated with it.
struct AnimationSet : Object {
    int32_t& capacity() { return field<int32_t>(0x48); }
    Ptr<Animation>& animations() { return field<Ptr<Animation>>(0x4c); }
};
} // namespace pc2::sim
