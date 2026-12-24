#include <algorithm>
#include <cstring>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kLowestStage = 3, kStages = 4;        // of the headquarters that allow crime
Person* person_of(const Employee* e) { return game().person(e->person); }
bool waits_outside(Person* p) { return p->task() == Task::None && p->stands_at() && p->has_arrived(); }
} // namespace

int32_t Company::workers(uint32_t profession) {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += company_ports().workers(r, profession);
    return n;
}
int32_t Company::average_worker() {
    CompanyPorts& ports = company_ports();
    int32_t sum = 0, n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        for (Ptr<Object>* w : items<Ptr<Object>>(r->workers())) sum += ports.ability(w->get()) + ports.motivation(w->get());
        n += r->workers().count;
    }
    return n ? sum / n : 0;
}

void Company::hire(int32_t id, PersonKind kind) {
    CompanyPorts& ports = company_ports();
    Person* const p = game().person(id);
    if (!p) return;
    p->company() = number();
    if (kind != PersonKind::Courier) ports.dress(p);
    if (p->inside()) ports.live_in(p, headquarters().get());
    else ports.move_to(p, headquarters().get());
    auto* const e = static_cast<Employee*>(host().allocate(sizeof(Employee)));
    *e = {id, kind};
    staff().add(e);
}
void Company::dismiss(int32_t id) {
    CompanyPorts& ports = company_ports();
    Person* const p = game().person(id);
    if (!p) return;
    p->company() = -1;
    ports.live_somewhere(p);
    ports.set_task(p, Task::None);
    p->restaurant() = -1;
    if (p->inside()) p->leaves() = 1;
    else ports.send_home(p);
    forget_employee(id);
}
void Company::dismiss_person(Person* p) { if (Employee* const e = employee(p)) dismiss(e->person); }
void Company::lose(int32_t id) {
    Person* const p = game().person(id);
    if (!p) return;
    p->company() = -1;
    p->restaurant() = -1;
    forget_employee(id);
}
// When nobody has the id, the last one is taken from the list. The original does the same.
void Company::forget_employee(int32_t id) {
    Employee* last = nullptr;
    for (Employee* e : items<Employee>(staff())) {
        last = e;
        if (e->person == id) break;
    }
    staff().remove_item(address_of(last));                              // the entry itself is never released
}
Employee* Company::employee(Person* p) {
    for (Employee* e : items<Employee>(staff())) if (person_of(e) == p) return e;
    return nullptr;
}

int32_t Company::available(int32_t kind) {
    int32_t n = 0;
    for (Employee* e : items<Employee>(staff())) {
        Person* const p = person_of(e);
        n += !company_ports().is_gone(p) && (kind == kAny || int32_t(p->kind()) == kind);
    }
    return n;
}
int32_t Company::available_away(int32_t kind) {
    int32_t n = 0;
    for (Employee* e : items<Employee>(staff())) {
        Person* const p = person_of(e);
        n += (kind == kAny || int32_t(p->kind()) == kind) && p->has_arrived() == 1 && p->stands_at() != headquarters() && !company_ports().is_gone(p);
    }
    return n;
}
int32_t Company::idle(PersonKind kind) {
    int32_t n = 0;
    for (Employee* e : items<Employee>(staff())) if (Person* const p = person_of(e); e->kind == kind) n += waits_outside(p) && !p->inside();
    return n;
}
Employee* Company::find_idle(PersonKind kind) {
    for (Employee* e : items<Employee>(staff()))
        if (Person* const p = person_of(e); !company_ports().is_gone(p) && e->kind == kind && waits_outside(p) && !p->inside()) return e;
    return nullptr;
}
Employee* Company::weakest_idle(PersonKind kind) {
    Employee* weakest = nullptr;
    int32_t health = 101;
    for (Employee* e : items<Employee>(staff())) {
        Person* const p = person_of(e);
        if (e->kind == kind && waits_outside(p) && p->health() < health) { health = p->health(); weakest = e; }
    }
    return weakest;
}
int32_t Company::guards_of(Restaurant* r, PersonKind kind) {
    int32_t n = 0;
    for (Employee* e : items<Employee>(staff()))
        if (e->kind == kind) { Person* const p = person_of(e); n += p->task() == Task::GuardRestaurant && p->restaurant() == r->id(); }
    return n;
}
int32_t Company::staff_inside(Restaurant* r, PersonKind kind, Task task) {
    int32_t n = 0;
    for (Employee* e : items<Employee>(staff()))
        if (e->kind == kind) { Person* const p = person_of(e); n += p->inside() && p->building() == r->building() && (p->task() == task || task == Task::None); }
    return n;
}
Employee* Company::guard_of(Restaurant* r, int32_t inside) {
    for (Employee* e : items<Employee>(staff())) {
        if (e->kind != PersonKind::Guard) continue;
        Person* const p = person_of(e);
        if (p->inside() == inside && p->task() == Task::GuardRestaurant && p->restaurant() == r->id()) return e;
    }
    return nullptr;
}

// After training everybody of that kind is in good health and wears the clothes of the new level.
void Company::train_guards() { ++guard_level(); refresh_staff(PersonKind::Guard); }
void Company::train_thugs() { ++thug_level(); refresh_staff(PersonKind::Thug); }        // they always wear the same
void Company::train_gangsters() { ++gangster_level(); refresh_staff(PersonKind::Gangster); }
void Company::refresh_staff(PersonKind kind) {
    for (Employee* e : items<Employee>(staff())) {
        if (e->kind != kind) continue;
        Person* const p = person_of(e);
        p->health() = 100;
        if (kind != PersonKind::Thug) company_ports().dress(p);
    }
}
int32_t Company::guard_training_price() {
    constexpr int32_t kPrices[kMostLevel] = {0, 20'000, 50'000};
    if (guard_level() >= kMostLevel) return 0;
    return (100 - 30 * player()->talent(Talent::Guard)) * kPrices[guard_level()] / 100;
}
// The second level needs headquarters of stage 5, the third of stage 6.
int32_t Company::crime_training_price(int32_t level_now, int32_t first, int32_t second) {
    const int32_t stage = level();
    const int32_t price = level_now == 1 && stage > 4 ? first : level_now == 2 && stage > 5 ? second : 0;
    return price ? (10 - player()->talent(Talent::Gangster)) * price * 10 / 100 : -1;
}
int32_t Company::thug_training_price() { return crime_training_price(thug_level(), 20'000, 40'000); }
int32_t Company::gangster_training_price() { return crime_training_price(gangster_level(), 30'000, 60'000); }
bool Company::buy_guard_training() {
    int32_t& dear = game().missions().dear_guard_training();
    const bool own = game().is_own(this);
    int32_t price = guard_training_price();
    if (!price) return true;
    if (own && dear) price = price * 15 / 10;
    if (!pay(Expense::Guards, float(price), true, kAny)) return false;
    if (own && dear) --dear;
    train_guards();
    return true;
}

int32_t Company::trait(PersonKind kind, Trait t) {
    // By level 1..3: chance of success, strength, health.
    constexpr int32_t kThug[kMostLevel][3] = {{35, 10, 50}, {70, 15, 60}, {100, 30, 70}};
    constexpr int32_t kGangster[kMostLevel][3] = {{0, 20, 60}, {0, 30, 90}, {0, 40, 120}};
    constexpr int32_t kGuard[kMostLevel][3] = {{0, 20, 100}, {0, 30, 200}, {0, 40, 300}};
    // Missions make the player's own guards and gangsters stronger or weaker, each time by half or by a tenth.
    const auto changed = [](int32_t v, int32_t better, int32_t worse) {
        for (; better > 0; --better) v = v * 15 / 10;
        for (; worse > 0; --worse) v = v * 9 / 10;
        return v;
    };
    Missions& m = game().missions();
    switch (kind) {
    case PersonKind::Thug: return kThug[thug_level() - 1][int(t)];
    case PersonKind::Gangster: {
        const int32_t v = kGangster[gangster_level() - 1][int(t)];
        return t == Trait::Strength ? changed(v, m.stronger_gangsters(), m.weaker_gangsters()) : v;
    }
    case PersonKind::Guard: {
        const int32_t v = kGuard[guard_level() - 1][int(t)];
        return t == Trait::Strength ? changed(v, m.stronger_guards(), m.weaker_guards()) :
               t == Trait::Health ? changed(v, m.healthier_guards(), m.sicklier_guards()) : v;
    }
    default: return 0;
    }
}
int32_t Company::most_staff(PersonKind kind) {
    constexpr int32_t kGangsters[kStages] = {0, 0, 5, 10}, kThugs[kStages] = {0, 5, 10, 15}, kCouriers[kStages] = {5, 10, 15, 20};
    const int32_t stage = level() - kLowestStage;
    if (stage < 0) return 0;
    switch (kind) {
    case PersonKind::Gangster: return kGangsters[stage];
    case PersonKind::Thug: return kThugs[stage];
    case PersonKind::Courier: return kCouriers[stage];
    default: return 0;
    }
}

bool Company::has_staff_at(Building* b) {
    if (!b) return false;
    const auto works_here = [&](Person* p) { return p->task() != Task::None && p->whereabouts() == b; };
    for (Employee* e : items<Employee>(staff())) if (works_here(person_of(e))) return true;
    for (Person* p : items<Person>(game().persons())) if (p->kind() == PersonKind::Punk && p->company() == number() && works_here(p)) return true;
    return false;
}
// Who of ours is at a building, and what they are doing. counts: punks, couriers, thugs, gangsters; each first outside, then inside.
// The tasks are added to a text, by name or, when there are too many, only their sort.
void Company::staff_report(Building* b, int32_t counts[8], char* tasks) {
    constexpr int kTasks = 30, kMostNames = 4;
    bool active[kTasks] = {};
    const auto count = [&](Person* p, int32_t column) {
        if (p->task() == Task::None || p->whereabouts() != b) return;
        active[int(p->task())] = true;
        if (column >= 0) ++counts[column * 2 + (p->inside() != 0)];
    };
    for (Employee* e : items<Employee>(staff())) {
        Person* const p = person_of(e);
        count(p, p->kind() == PersonKind::Courier ? 1 : p->kind() == PersonKind::Thug ? 2 : p->kind() == PersonKind::Gangster ? 3 : -1);
    }
    for (Person* p : items<Person>(game().persons())) if (p->kind() == PersonKind::Punk && p->company() == number()) count(p, 0);

    CompanyPorts& ports = company_ports();
    const auto is_attack = [](Task t) {
        return t == Task::BombHeadquarters || t == Task::AttackHeadquarters || t == Task::DestroyEverything || t == Task::Attack || t == Task::Bomb || t == Task::BombWarehouse;
    };
    int found = 0;
    bool attack = false, annoyance = false;
    for (int t = 0; t < kTasks; ++t) if (active[t]) { ++found; (is_attack(Task(t)) ? attack : annoyance) = true; }
    if (found > kMostNames) {
        std::strcat(tasks, ports.text(Text::Attack));
        // Annoyances without an attack are called an attack as well: a mistake of the original.
        if (attack && annoyance) { std::strcat(tasks, ","); std::strcat(tasks, ports.text(Text::Annoyances)); }
        return;
    }
    for (int t = 0; t < kTasks; ++t) {
        if (!active[t]) continue;
        if (const char* const name = ports.task_name(Task(t))) std::strcat(tasks, name);
        std::strcat(tasks, ",");
    }
    tasks[std::strlen(tasks) - 1] = 0;      // the last comma. The original writes in front of a text that is empty
}
// place: a restaurant (0..19), a warehouse (20..39) or the headquarters of another company, as on its page.
bool Company::staff_report_for(Company& where, int32_t place, int32_t counts[8], char* tasks) {
    constexpr int32_t kWarehouses = 20, kHeadquarters = 40;
    Building* b = nullptr;
    if (place < kWarehouses) { if (Restaurant* const r = where.restaurants().at<Restaurant>(place)) b = r->building().get(); else return false; }
    else if (place < kHeadquarters) { if (Warehouse* const w = where.warehouses().at<Warehouse>(place - kWarehouses)) b = w->building().get(); else return false; }
    else { b = where.headquarters().get(); if (!b) return false; }
    staff_report(b, counts, tasks);
    return true;
}

void Company::demand_protection(Restaurant* r, int32_t price, Employee* who) {
    protection_price()[r->company()] = price;
    protection_hours()[r->company()] = 0;
    company_ports().send_to_demand(person_of(who), r);
}
void Company::start_protection(int32_t payer) {
    protects()[payer] = 1;
    protection_hours()[payer] = 0;
    protection_income()[payer] = 0;
}
void Company::end_protection(int32_t payer, int32_t ended_by, bool staff_too) {
    const bool by_us = ended_by == number();
    protects()[payer] = 0;
    protection_hours()[payer] = 0;
    protection_income()[payer] = 0;
    if (by_us) protection_price()[payer] = 0;
    if (staff_too) recall_collectors(payer, by_us);
}
void recall_collectors(int32_t payer, bool home) {
    CompanyPorts& ports = company_ports();
    for (Person* p : items<Person>(game().persons())) {
        if (p->kind() != PersonKind::Gangster || (p->task() != Task::DemandProtectionMoney && p->task() != Task::CollectProtectionMoney)) continue;
        if (p->stands_at()->company() != payer) continue;
        if (!home) { ports.set_task(p, Task::CollectProtectionMoney); continue; }
        ports.stop_task(p);
        if (p->inside()) p->leaves() = 1;
    }
}
} // namespace pc2::sim
