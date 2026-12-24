#include <utility>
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
int Restaurant::count_present(uint32_t job) {
    int count = 0;
    for (int i = 0; i < staff().count; ++i) {
        const Shift* const s = staff().at<Shift>(i);
        if (!s || (job != uint32_t(kAll) && uint32_t(s->employee->job()) != job)) continue;
        count += bool(game().person_of(*s->employee)->building());
    }
    return count;
}
bool Restaurant::is_open(int minutes_ahead) {
    if (closed() || !count_present(uint32_t(Job::Cook))) return false;
    constexpr int kMinutesPerStep = 5;
    uint32_t hour = game().clock().hour;
    const int minute = game().clock().shown_step * kMinutesPerStep + minutes_ahead;
    if (minute > 59) hour += uint32_t(minute) / 60;
    return open_hours()[int32_t(hour) > 23 ? hour % 24 : hour];
}
int Restaurant::shift_of(Employee* e) {
    for (int i = 0; e && i < staff().count; ++i) {
        int32_t id;
        if (entry<Shift>(staff(), i, id)->employee.get() == e) return id;
    }
    return -1;
}

int Restaurant::hire(Shift* s, uint32_t job, int slot) {
    Employee& e = *s->employee;
    e.restaurant() = number();
    e.company() = company();
    ports().set_wage(e, ports().expected_wage(e, player_of(company_of(*this))));
    s->slot = slot;
    Person& p = *game().person_of(e);
    City& c = *game().city(city());
    // Somewhere to live, as near as possible.
    Building* home = nullptr;
    for (int radius = 200; !home; radius += 100) {
        List* const homes = ports().homes_near(c, *c.map()->node(Graph::Footpaths, building()->entrance()), radius);
        if (homes->count) home = homes->at<Building>(int(random().in_range(0, uint32_t(homes->count - 1))));
        delete_list(homes);
    }
    p.home() = home;
    p.until_slot() = Person::kNoSlot;
    ports().set_off_duty(p, this, true);
    ports().set_errand(p, Person::NoErrand);
    p.target() = -1;
    constexpr int32_t kKinds[] = {Person::CookKind, Person::ManagerKind, Person::WaiterKind, Person::HelperKind};
    int32_t kind = -1;
    if (job < 4) p.next_kind() = kind = kKinds[job];
    ports().stop_walking(p);
    const int id = staff().add(s);
    check_staff();
    staff_changed();
    std::swap(p.kind(), kind);
    ports().live_in(p, p.home().get());
    p.kind() = kind;
    return id;
}
void Restaurant::dismiss(Shift* s, int keep_view) {
    if (s->employee == manager()) manager() = nullptr;
    if (const int id = staff().id_of(address_of(s)); id != -1) {
        Employee& e = *staff().at<Shift>(id)->employee;
        Person& p = *game().person_of(e);
        if (p.condition() != 1) ports().pay_wage(e);
        p.until_slot() = Person::kNoSlot;
        if (e.job() == Job::Helper && p.errand() == Person::Restocking) ports().stop_restocking(p, *this);
        staff().remove(id);
        if (!keep_view && game().shown_person().get() == &p) ports().notify(RestaurantPorts::Notice::StaffLeft);
        ports().set_errand(p, Person::NoErrand);
        p.target() = -1;
        staff_changed();
    }
    check_staff();
}

void Restaurant::staff_changed() {
    std::fill_n(open_hours(), 24, uint8_t(0));
    for (int i = 0; i < staff().count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        if (s.employee->job() != Job::Cook) continue;
        // For a cook without a shift, slot -1, the first three writes hit style_of_room() in front of the table.
        for (int hour = s.slot * 3, left = 9; left; --left, hour = hour >= 23 ? 0 : hour + 1) open_hours()[hour] = 1;
    }
    ports().notify(RestaurantPorts::Notice::StaffHours);
    rate_staff();
}

namespace {
void warn(Restaurant& r, int sign, bool missing) {
    Building& b = *r.building();
    ports().set_sign(*game().city(b.city()), b, sign, missing);
}
} // namespace
void Restaurant::check_staff() {
    bool complete = true;
    const auto check = [&](Job job, int sign) {
        const bool missing = !count_staff(uint32_t(job));
        warn(*this, sign, missing);
        complete &= !missing;
    };
    check(Job::Cook, NoCook);
    check(Job::Waiter, NoWaiter);
    check(Job::Helper, NoHelper);
    warnings() = complete ? warnings() & (0xff & ~StaffMissing) : warnings() | StaffMissing;
}
void Restaurant::check_stock() {
    constexpr int kEnough = 400'000;
    int grams = 0;
    for (int i = 0; i < stocks().count && grams < kEnough; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) grams += s.grams;
    warn(*this, NoStock, grams < kEnough);
}
void Restaurant::check_menu() {
    bool any = bool(own_pizza());
    if (!any) if (Company* const c = game().company(company())) any = ports().count_pizzas(*c) > 0;
    warn(*this, NoPizza, !any);
    warnings() = any ? warnings() & (0xff & ~PizzaMissing) : warnings() | PizzaMissing;
}
bool Restaurant::check_equipment() {
    const bool missing = count_usable_chairs() < 4 || count_furniture(uint32_t(FurnitureKind::Oven)) < 1;
    warn(*this, NoEquipment, missing);
    warnings() = missing ? warnings() | EquipmentMissing : warnings() & (0xff & ~EquipmentMissing);
    return missing;
}
void Restaurant::check_all() {
    if (pending_change() == BlowUp) {
        // The signs are those of the city that the user sees.
        ports().set_sign(*game().city(game().city_number()), *building(), AllSigns, false);
        return;
    }
    check_menu();
    check_staff();
    check_stock();
    check_equipment();
}
void Restaurant::menu_changed() {
    menu_rated() = 0;
    check_menu();
}
void Restaurant::set_own_pizza(Pizza* p) {
    own_pizza() = p;
    ports().menus_changed(company_of(*this));
    ports().notify(RestaurantPorts::Notice::Menu);
    check_menu();
}
void Restaurant::remove_own_pizza() { set_own_pizza(nullptr); }

// The effects of the manager's orders. The manager's ability was to change the bad ones, but only a negative ability does.
namespace { int softened(Restaurant& r, int effect) { return effect < 0 ? effect + std::min(ports().ability(*r.manager()) / 20, 0) : effect; } }
double Restaurant::purchase_factor() { return manager() ? (softened(*this, haggling() >> 1) + 100) * double(0.01f) : 1; }
double Restaurant::speed_factor() { return manager() ? (softened(*this, (staff_pressure() - courtesy()) >> 1) + 100) * double(0.01f) : 1; }
int Restaurant::courtesy_bonus() { return manager() ? softened(*this, (courtesy() + haggling()) >> 2) : 0; }
int Restaurant::pressure_effect() { return manager() ? -(staff_pressure() / std::max(ports().skill(*manager()) / 10, 1)) : 0; }
void Restaurant::add_pressure() { report().pressure += staff_pressure(); }
void Restaurant::update_speeds() {
    const Locked lock(game().map_lock());
    for (int i = 0; i < staff().count; ++i) {
        const Shift* const s = staff().at<Shift>(i);
        if (!s) continue;
        Person& p = *game().person_of(*s->employee);
        if (p.building()) ports().set_walking_speed(p, speed_factor() * ports().speed(*s->employee));
    }
}
// Work under pressure in the last three slots, softened by the manager.
int Restaurant::motivation_loss(int kind) {
    if (!manager()) return 0;
    int job;
    switch (kind) {
    case Person::CookKind: job = int(Job::Cook); break;
    case Person::WaiterKind: job = int(Job::Waiter); break;
    case Person::HelperKind: job = int(Job::Helper); break;
    default: return 0;
    }
    double sum = 0;
    for (int back = 1; back <= 3; ++back) {
        const SlotReport& r = reports()[(game().three_hours() - back) & 7];
        if (r.present[job] && r.steps) sum += (1 - double(r.idle[job]) / r.present[job]) * (double(r.pressure) / r.steps);
    }
    return truncated(float(sum * 0.3333f) / double(std::max(ports().ability(*manager()) / 10, 1)));
}
// How many steps the pizzas take, with the other cooks at the ovens.
int Restaurant::baking_time(Employee* cook, int pizzas) {
    int busy = 0;
    for (int i = 0; i < staff().count; ++i) {
        Employee& e = employee_at(staff(), i);
        if (e.job() != Job::Cook || &e == cook) continue;
        Person* const p = game().person_of(e);
        busy += p && p->building() && p->activity() == Person::Baking;
    }
    List* const ovens = furniture_of(uint32_t(FurnitureKind::Oven));
    int count = 0, steps = 0;
    for (int i = 0; i < ovens->count; ++i) if (Furniture* const f = ovens->at<Furniture>(i)) { steps += baking_steps(*game().type_of(*f)); ++count; }
    delete_list(ovens);
    if (count < 1) return 180;
    float oven = float(double(steps) / count);
    if (busy >= count) oven = float(double(busy + 1) * oven / count);
    const double work = pizzas * 15.0 / std::max(ports().ability(*cook), 30);
    return truncated(std::max(work, double(oven)) * 0.625);
}

// Every hour: staff comes and goes.
void Restaurant::send_staff(int hour) {
    const int slot = game().three_hours(), count = staff().count;
    for (int i = 0; i < count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        Employee* const e = s.employee.get();
        if (!e) continue;
        Person& p = *game().person_of(*e);
        if (s.slot == -1) continue;
        if (!p.off_duty() && p.waits_for_shift() && p.until_slot() == Person::kNoSlot) ports().set_off_duty(p, nullptr, true);

        const bool free = p.off_duty() && p.until_slot() == Person::kNoSlot;
        if (free && !p.building() && is_on_shift(e, uint32_t((hour + 2) / 3) & 7)) { // sets out an hour or two early
            if (p.condition() == 1) continue;
            ports().set_off_duty(p, this, false);
            ports().send_to(p, 1, *building());
            p.until_slot() = (s.slot + 3) & 7;
            constexpr Expense kWages[] = {Expense::Cooks, Expense::Managers, Expense::Waiters, Expense::Helpers};
            if (const int job = int(e->job()); job < 4) spend(int(kWages[job]), float(e->wage()), false, kAll);
            continue;
        }
        if (p.building() && !is_on_shift(e, uint32_t(slot) & 7) && !is_on_shift(e, uint32_t(slot + 1) & 7)) {
            ports().set_off_duty(p, this, true);
            p.until_slot() = (slot + 1) % 8;
            constexpr int kGoodbye = 5;
            ports().say(*this, p.kind(), kGoodbye, !p.woman());
            continue;
        }
        if (p.until_slot() == slot) {
            if (!p.off_duty()) ports().set_off_duty(p, this, true);
            p.until_slot() = Person::kNoSlot;
        }
    }
}
} // namespace pc2::sim
