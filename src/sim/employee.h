#pragma once
#include "sim/object.h"

namespace pc2::sim {
struct Employee : Object {
    int32_t& person() { return field<int32_t>(0x814); }     // id
};
} // namespace pc2::sim
