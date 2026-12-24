#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Employee;
struct Map;
struct Recipe;
struct Restaurant : Object {
    static constexpr uint32_t kBytes = 0x1a3c;
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }                            // id
    int32_t& size() { return field<int32_t>(0x38); }                            // 0..2
    int32_t& number() { return field<int32_t>(0x3c); }                          // id within the company
    char* name() { return &field<char>(0x04); }
    Ptr<Employee>& manager() { return field<Ptr<Employee>>(0x14c4); }
    Ptr<Recipe>& own_pizza() { return field<Ptr<Recipe>>(0x14dc); }            // sold here only, besides the menu
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }
    List& staff() { return field<List>(0x1500); }                               // entries begin with a pointer to the employee
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    uint8_t& is_built() { return field<uint8_t>(0x16f4); }                      // built, not leased
    List& furniture() { return field<List>(0x16f8); }
    int32_t& margin_percent() { return field<int32_t>(0x14a8); }                // on the ingredients of a pizza
    int32_t& margin_fixed() { return field<int32_t>(0x14ac); }
};
} // namespace pc2::sim
