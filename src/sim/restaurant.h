#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Restaurant : Object {
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }                            // id
    int32_t& size() { return field<int32_t>(0x38); }                            // 0..2
    int32_t& number() { return field<int32_t>(0x3c); }                          // id within the company
    int32_t& margin_percent() { return field<int32_t>(0x14a8); }                // on the ingredients of a pizza
    int32_t& margin_fixed() { return field<int32_t>(0x14ac); }
};
} // namespace pc2::sim
