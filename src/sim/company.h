#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Company : Object {
    List& recipes() { return field<List>(0x110); }
    List& restaurants() { return field<List>(0x148); }
};
} // namespace pc2::sim
