#pragma once
#include "sim/object.h"

namespace pc2::sim {
enum class Job : uint8_t { Cook = 0, Manager = 1, Waiter = 2, Helper = 3 };

// Somebody who works for a restaurant. On the map a Person stands for the employee.
struct Employee : Object {
    int32_t& base_skill() { return field<int32_t>(0x04); }
    int32_t& base_speed() { return field<int32_t>(0x08); }
    int32_t& motivation() { return field<int32_t>(0x0c); }
    int32_t& base_health() { return field<int32_t>(0x10); }
    int32_t& age() { return field<int32_t>(0x38); }
    int32_t& wage() { return field<int32_t>(0x3c); }
    int32_t& person() { return field<int32_t>(0x814); }     // in Game::persons
    int32_t& company() { return field<int32_t>(0x81c); }
    int32_t& restaurant() { return field<int32_t>(0x820); }
    Job& job() { return field<Job>(0x824); }
    enum Duty : uint8_t { Restock = 4 };
    uint8_t& duty() { return field<uint8_t>(0x825); }       // of a helper
};
} // namespace pc2::sim
