#include "sim/restaurant_internal.h"

namespace pc2::sim {
bool Restaurant::is_on_shift(Employee* e, uint32_t slot) {
    for (int i = 0; i < staff().count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        if (s.employee.get() != e) continue;
        const uint32_t first = uint32_t(s.slot);
        return slot == first || slot == ((first + 1) & 7) || slot == ((first + 2) & 7);
    }
    return false;
}
int Restaurant::count_staff(uint32_t job) {
    int count = 0;
    for (int i = 0; i < staff().count; ++i) count += job == uint32_t(kAll) || uint32_t(staff().at<Shift>(i)->employee->job()) == job;
    return count;
}

// The effects of the manager's orders. The manager's ability was to change the bad ones, but only a negative ability does.
namespace { int softened(Restaurant& r, int effect) { return effect < 0 ? effect + std::min(ports().ability(*r.manager()) / 20, 0) : effect; } }
double Restaurant::purchase_factor() { return manager() ? (softened(*this, haggling() >> 1) + 100) * double(0.01f) : 1; }
double Restaurant::speed_factor() { return manager() ? (softened(*this, (staff_pressure() - courtesy()) >> 1) + 100) * double(0.01f) : 1; }
int Restaurant::courtesy_bonus() { return manager() ? softened(*this, (courtesy() + haggling()) >> 2) : 0; }
int Restaurant::pressure_effect() { return manager() ? -(staff_pressure() / std::max(ports().skill(*manager()) / 10, 1)) : 0; }
} // namespace pc2::sim
