#pragma once
#include "sim/object.h"

namespace pc2::sim {
enum class Profession : uint8_t { Cook, Manager, Waiter, ErrandBoy, Any = 0xff };

// Somebody who works for a restaurant. On the map a Person stands for the employee.
struct Employee : Object {
    int32_t& base_skill() { return field<int32_t>(0x04); }
    int32_t& base_speed() { return field<int32_t>(0x08); }
    int32_t& motivation() { return field<int32_t>(0x0c); }
    int32_t& base_health() { return field<int32_t>(0x10); }
    int32_t& wage() { return field<int32_t>(0x3c); }
    Profession& profession() { return field<Profession>(0x824); }
};
// The staff list: who works from which three-hour slot on, for three slots.
struct Shift { Ptr<Employee> employee; int32_t slot; };
// Somebody who looks for work. The hired one's record becomes his Shift.
struct Applicant { Ptr<Employee> employee; int32_t place; };
} // namespace pc2::sim
