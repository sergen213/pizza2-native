#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Map;
struct Restaurant : Object {
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }                            // id
    int32_t& size() { return field<int32_t>(0x38); }                            // 0..2
    int32_t& number() { return field<int32_t>(0x3c); }                          // id within the company
    char* name() { return &field<char>(0x04); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }
    List& staff() { return field<List>(0x1500); }                               // entries begin with a pointer to the employee
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    List& furniture() { return field<List>(0x16f8); }
    int32_t& margin_percent() { return field<int32_t>(0x14a8); }                // on the ingredients of a pizza
    int32_t& margin_fixed() { return field<int32_t>(0x14ac); }
    int32_t& rent() { return field<int32_t>(0x14b0); }                          // for a day
};
} // namespace pc2::sim
