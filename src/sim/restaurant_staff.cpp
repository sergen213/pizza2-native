// The staff of a restaurant: shifts, service, and what its manager does.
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
    for (int i = 0; i < staff().count; ++i) count += job == uint32_t(kAll) || uint32_t(staff().at<Shift>(i)->employee->profession()) == job;
    return count;
}
int Restaurant::count_present(uint32_t job) {
    int count = 0;
    for (int i = 0; i < staff().count; ++i) {
        const Shift* const s = staff().at<Shift>(i);
        if (!s || (job != uint32_t(kAll) && uint32_t(s->employee->profession()) != job)) continue;
        count += bool(s->employee->person()->inside());
    }
    return count;
}
bool Restaurant::is_open(int minutes_ahead) {
    if (closed() || !count_present(uint32_t(Profession::Cook))) return false;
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
    e.set_wage(e.usual_wage(&player_of(company_of(*this))));
    s->slot = slot;
    Person& p = *e.person();
    City& c = *game().city(city());
    // Somewhere to live, as near as possible.
    Building* home = nullptr;
    constexpr int kFirstRadius = 200, kFarther = 100;
    for (int radius = kFirstRadius; !home; radius += kFarther) {
        List* const homes = c.buildings_near(*c.map(), BuildingType(0), *c.map()->node(Graph::Footpaths, building()->door()), radius, false);
        if (homes->count) home = homes->at<Building>(int(random().in_range(0, uint32_t(homes->count - 1))));
        delete_list(homes);
    }
    p.home() = home;
    p.until_slot() = Person::kNoSlot;
    p.end_shift(this, true);
    p.set_job(Job::None);
    p.goal() = -1;
    constexpr Role kRoles[] = {Role::Cook, Role::Manager, Role::Waiter, Role::ErrandBoy};
    Role role{-1};
    if (job < 4) p.next_role() = role = kRoles[job];
    p.stop_walking();
    const int id = staff().add(s);
    check_staff();
    staff_changed();
    std::swap(p.role(), role);
    p.move_home(0, p.home().get());
    p.role() = role;
    return id;
}
void Restaurant::dismiss(Shift* s, int keep_view) {
    if (s->employee == manager()) manager() = nullptr;
    if (const int id = staff().id_of(address_of(s)); id != -1) {
        Employee& e = *staff().at<Shift>(id)->employee;
        Person& p = *e.person();
        if (p.condition() != Condition::Abducted) e.leave_restaurant();
        p.until_slot() = Person::kNoSlot;
        if (e.profession() == Profession::ErrandBoy && p.job() == Job::FillStock) p.return_stock(*this);
        staff().remove(id);
        if (!keep_view && game().shown_person().get() == &p) tell_window(game().main_window(), kShowFirstPage2);
        p.set_job(Job::None);
        p.goal() = -1;
        staff_changed();
    }
    check_staff();
}

static constexpr int kWarnings = 0xff;                      // the higher ones are not used and go with every change
void Restaurant::staff_changed() {
    std::fill_n(open_hours(), 24, uint8_t(0));
    for (int i = 0; i < staff().count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        if (s.employee->profession() != Profession::Cook) continue;
        // For a cook without a shift, slot -1, the first three writes hit style_of_room() in front of the table.
        constexpr int kHoursOfShift = 9;
        for (int hour = s.slot * 3, left = kHoursOfShift; left; --left, hour = hour >= 23 ? 0 : hour + 1) open_hours()[hour] = 1;
    }
    tell_window(game().page(), kStaffHasChanged);
    tell_window(game().main_window(), kStaffHasChanged);
    rate_staff();
}

namespace {
void warn(Restaurant& r, int sign, bool missing) {
    Building& b = *r.building();
    Map& map = *game().city(b.city())->map();
    if (missing) b.show_signs(map, sign);
    else b.hide_signs(map, sign);
}
} // namespace
void Restaurant::check_staff() {
    bool complete = true;
    const auto check = [&](Profession job, int sign) {
        const bool missing = !count_staff(uint32_t(job));
        warn(*this, sign, missing);
        complete &= !missing;
    };
    check(Profession::Cook, NoCook);
    check(Profession::Waiter, NoWaiter);
    check(Profession::ErrandBoy, NoHelper);
    warnings() = complete ? warnings() & (kWarnings & ~StaffMissing) : warnings() | StaffMissing;
}
void Restaurant::check_stock() {
    constexpr int kEnough = 400'000;
    int grams = 0;
    for (int i = 0; i < stocks().count && grams < kEnough; ++i) if (const Stock& s = *stocks().at<Stock>(i); s.delivered) grams += s.grams;
    warn(*this, NoStock, grams < kEnough);
}
void Restaurant::check_menu() {
    bool any = bool(own_pizza());
    if (!any) if (Company* const c = game().company_or_none(company())) any = c->recipes_on_menu() > 0;
    warn(*this, NoPizza, !any);
    warnings() = any ? warnings() & (kWarnings & ~PizzaMissing) : warnings() | PizzaMissing;
}
bool Restaurant::check_equipment() {
    const bool missing = count_usable_chairs() < 4 || count_furniture(uint32_t(FurnitureKind::Oven)) < 1;
    warn(*this, NoEquipment, missing);
    warnings() = missing ? warnings() | EquipmentMissing : warnings() & (kWarnings & ~EquipmentMissing);
    return missing;
}
void Restaurant::check_all() {
    if (pending_change() == BlowUp) {
        // The signs are those of the city that the user sees.
        building()->hide_signs(*game().city(game().current_city())->map(), AllSigns);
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
void Restaurant::set_own_pizza(Recipe* p) {
    own_pizza() = p;
    company_of(*this).menu_changed();
    tell_window(game().page(), kMenuHasChanged);
    check_menu();
}
void Restaurant::remove_own_pizza() { set_own_pizza(nullptr); }

// The effects of the manager's orders. The manager's ability was to change the bad ones, but only a negative ability does.
namespace { int softened(Restaurant& r, int effect) { return effect < 0 ? effect + std::min(r.manager()->ability() / 20, 0) : effect; } }
double Restaurant::purchase_factor() { return manager() ? (softened(*this, haggling() >> 1) + 100) * double(0.01f) : 1; }
double Restaurant::speed_factor() { return manager() ? (softened(*this, (staff_pressure() - courtesy()) >> 1) + 100) * double(0.01f) : 1; }
int Restaurant::courtesy_bonus() { return manager() ? softened(*this, (courtesy() + haggling()) >> 2) : 0; }
int Restaurant::pressure_effect() { return manager() ? -(staff_pressure() / std::max(manager()->skill() / 10, 1)) : 0; }
void Restaurant::add_pressure() { report().pressure += staff_pressure(); }
void Restaurant::update_speeds() {
    const Locked lock(game().figures_lock());
    for (int i = 0; i < staff().count; ++i) {
        const Shift* const s = staff().at<Shift>(i);
        if (!s) continue;
        Person& p = *s->employee->person();
        if (p.inside()) p.set_speed(speed_factor() * s->employee->speed());
    }
}
// Work under pressure in the last three slots, softened by the manager.
int Restaurant::motivation_loss(Role role) {
    if (!manager()) return 0;
    int job;
    switch (role) {
    case Role::Cook: job = int(Profession::Cook); break;
    case Role::Waiter: job = int(Profession::Waiter); break;
    case Role::ErrandBoy: job = int(Profession::ErrandBoy); break;
    default: return 0;
    }
    double sum = 0;
    for (int back = 1; back <= 3; ++back) {
        const SlotReport& r = reports()[(game().three_hours() - back) & 7];
        if (r.present[job] && r.steps) sum += (1 - double(r.idle[job]) / r.present[job]) * (double(r.pressure) / r.steps);
    }
    return truncate(float(sum * 0.3333f) / double(std::max(manager()->ability() / 10, 1)));
}
// How many steps the pizzas take, with the other cooks at the ovens.
int Restaurant::baking_time(Employee* cook, int pizzas) {
    int busy = 0;
    for (int i = 0; i < staff().count; ++i) {
        Employee& e = employee_at(staff(), i);
        if (e.profession() != Profession::Cook || &e == cook) continue;
        Person* const p = e.person();
        busy += p && p->inside() && p->state() == State::Baking;
    }
    List* const ovens = furniture_of(uint32_t(FurnitureKind::Oven));
    int count = 0, steps = 0;
    for (int i = 0; i < ovens->count; ++i) if (Furniture* const f = ovens->at<Furniture>(i)) { steps += baking_steps(*f->type_of()); ++count; }
    delete_list(ovens);
    constexpr int kWithoutOven = 180;
    if (count < 1) return kWithoutOven;
    float oven = float(double(steps) / count);
    if (busy >= count) oven = float(double(busy + 1) * oven / count);
    const double work = pizzas * 15.0 / std::max(cook->ability(), 30);
    return truncate(std::max(work, double(oven)) * 0.625);
}

// Every hour: staff comes and goes.
void Restaurant::send_staff(int hour) {
    const int slot = game().three_hours(), count = staff().count;
    for (int i = 0; i < count; ++i) {
        const Shift& s = *staff().at<Shift>(i);
        Employee* const e = s.employee.get();
        if (!e) continue;
        Person& p = *e->person();
        if (s.slot == -1) continue;
        if (!p.off_duty() && p.hidden() && p.until_slot() == Person::kNoSlot) p.end_shift(nullptr, true);

        const bool free = p.off_duty() && p.until_slot() == Person::kNoSlot;
        if (free && !p.inside() && is_on_shift(e, uint32_t((hour + 2) / 3) & 7)) { // sets out an hour or two early
            if (p.condition() == Condition::Abducted) continue;
            p.end_shift(this, false);
            p.go_to(*building(), Errand::Visit);
            p.until_slot() = (s.slot + 3) & 7;
            constexpr Expense kWages[] = {Expense::Cooks, Expense::Managers, Expense::Waiters, Expense::Helpers};
            if (const int job = int(e->profession()); job < 4) spend(int(kWages[job]), float(e->wage()), false, kAll);
            continue;
        }
        if (p.inside() && !is_on_shift(e, uint32_t(slot) & 7) && !is_on_shift(e, uint32_t(slot + 1) & 7)) {
            p.end_shift(this, true);
            p.until_slot() = (slot + 1) % 8;
            window_ports().sound().say_in_restaurant(this, int32_t(p.role()), sentence::kGoodbye, p.is_man());
            continue;
        }
        if (p.until_slot() == slot) {
            if (!p.off_duty()) p.end_shift(this, true);
            p.until_slot() = Person::kNoSlot;
        }
    }
}
} // namespace pc2::sim
