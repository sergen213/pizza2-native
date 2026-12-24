#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Map;
struct Restaurant : Object {
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }
    List& staff() { return field<List>(0x1500); }           // entries begin with a pointer to the employee
    List& furniture() { return field<List>(0x16f8); }
};
} // namespace pc2::sim
