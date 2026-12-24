#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Anybody who walks on a map: guests, staff, vermin, crooks.
struct Person : Object {
    enum Kind : int32_t {
        CookKind = 0x11, WaiterKind = 0x13, HelperKind = 0x14,
    };
    enum Activity : int32_t { Baking = 0x0e, Complaining = 0x1a };
    static constexpr int32_t kNeverEnds = 0xff;
    int32_t& expected_rating() { return field<int32_t>(0x2c); }
    int32_t& kind() { return field<int32_t>(0x30); }
    int32_t& guest_type() { return field<int32_t>(0x34); }
    int32_t& activity() { return field<int32_t>(0x38); }
    int32_t& building() { return field<int32_t>(0x74); }    // 0: nowhere
};
} // namespace pc2::sim
