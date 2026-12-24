#pragma once
#include "sim/object.h"

namespace pc2::sim {
// Duties of an employee whose profession allows several.
enum class Duty : uint8_t { DeliverPizza = 1, FetchIngredients = 2 };

// The personal file of an employee; his figure is a Person.
struct Employee : Object {
    int32_t& motivation() { return field<int32_t>(0x0c); }
    int32_t& fitness() { return field<int32_t>(0x10); }
    int32_t& illness(int kind) { return field<int32_t>(0x14 + size_t(kind) * 4); } // hours; negative: on leave
    int32_t& training() { return field<int32_t>(0x20); }
    int32_t& company() { return field<int32_t>(0x81c); }        // -1: unemployed
    int32_t& restaurant() { return field<int32_t>(0x820); }     // -1: none
    uint8_t& profession() { return field<uint8_t>(0x824); }
    Duty& duty() { return field<Duty>(0x825); }
};
} // namespace pc2::sim
