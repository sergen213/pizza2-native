#pragma once
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
// The circle around a building in which it attracts guests.
struct Influence : Object {
    static constexpr uint32_t kBytes = 0x20;
    int32_t& base() { return field<int32_t>(0x08); }
    int32_t& company() { return field<int32_t>(0x0c); }                 // number or -1
    double& advertising() { return field<double>(0x10); }               // also negative
    int32_t& medals() { return field<int32_t>(0x18); }                  // bonus for medals of the last three years
    uint8_t& advertised() { return field<uint8_t>(0x1c); }              // in this hour

    Influence* create(int32_t size_class, int32_t company);
    Influence* create_unowned(int32_t size_class);
    Influence* load(Reader&);
    void read(Reader&);
    void save(Writer&);
    void set_size(int32_t size_class);
    void set_company(int32_t number) { company() = number; }
    int32_t radius();                                                   // 60..500, or what is there without a base
    void push(double step, double limit);                               // advertising moves its part towards the limit
    void fade();                                                        // once per hour, back to 0 unless something pushed
    void count_medals();
};
} // namespace pc2::sim
