// The guards and criminals of a company, their training, and people who are dismissed.
#include <algorithm>
#include <cstring>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/visits.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kLowestStage = 3, kStages = 4;        // of the headquarters that allow crime
Person* person_of(const Henchman* e) { return game().person(e->person); }
constexpr int32_t kAttack = 101, kAnnoyances = 103;     // phrases
const char* task_name(Job t) {                          // null: it has none
    switch (t) {
    case Job::Fight: return texts()[text_id::kAttackHeadquarters];
    case Job::Harass: return texts()[text_id::kCauseTrouble];
    case Job::PlantBomb: return texts()[text_id::kGraffiti];
    case Job::ReleaseRats: return texts()[text_id::kRats];
    case Job::ReleaseCockroaches: return texts()[text_id::kCockroaches];
    case Job::ReleaseWoodworms: return texts()[text_id::kWoodworms];
    case Job::PlantStinkBomb: return texts()[text_id::kStinkBomb];
    case Job::Abduct: return texts()[text_id::kKidnapping];
    case Job::DemandProtectionMoney: case Job::CollectProtectionMoney: return texts()[text_id::kProtectionMoney];
    case Job::PlantFireBomb: return texts()[text_id::kBomb];
    case Job::BlowUpHeadquarters: return texts()[text_id::kBombHeadquarters];
    case Job::BlowUpWarehouse: return texts()[text_id::kBombWarehouse];
    case Job::SmashFurniture: return texts()[text_id::kDestroyEverything];
    case Job::FrightenGuests: return texts()[text_id::kAttack];
    default: return nullptr;
    }
}
bool waits_outside(Person* p) { return p->job() == Job::None && p->building() && p->hidden(); }
} // namespace

int32_t Company::workers(uint32_t profession) {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) n += r->count_staff(profession);
    return n;
}
int32_t Company::average_worker() {
    int32_t sum = 0, n = 0;
    for (Restaurant* r : items<Restaurant>(restaurants())) {
        for (Ptr<Employee>* e : items<Ptr<Employee>>(r->staff())) sum += (*e)->skill() + (*e)->speed();
        n += r->staff().count;
    }
    return n ? sum / n : 0;
}

void Company::hire(int32_t id, Role kind) {
    Person* const p = game().person(id);
    if (!p) return;
    // Who is gone stays in the list until the hour ends, but he cannot walk to the headquarters any more: the original crashes.
    if (!p->inside() && !p->map()) return;
    p->hired_by() = number();
    if (kind != Role::Courier) p->take_weapon();
    if (p->inside()) p->move_home(int(BuildingType::Headquarters), headquarters().get());
    else p->settle_in(*headquarters());
    auto* const e = static_cast<Henchman*>(host().allocate(sizeof(Henchman)));
    *e = {id, kind};
    staff().add(e);
}
void Company::dismiss(int32_t id) {
    Person* const p = game().person(id);
    if (!p) return;
    p->hired_by() = -1;
    p->move_home(int(BuildingType::Jail), nullptr);
    p->set_job(Job::None);
    p->partner() = -1;
    if (p->inside()) p->sent_away() = 1;
    else p->go_to(p->need_home(), Errand::Stay);
    forget_employee(id);
}
void Company::dismiss_person(Person* p) { if (Henchman* const e = henchman(p)) dismiss(e->person); }
void Company::lose(int32_t id) {
    Person* const p = game().person(id);
    if (!p) return;
    p->hired_by() = -1;
    p->partner() = -1;
    forget_employee(id);
}
// When nobody has the id, the last one is taken from the list. The original does the same.
void Company::forget_employee(int32_t id) {
    Henchman* last = nullptr;
    for (Henchman* e : items<Henchman>(staff())) {
        last = e;
        if (e->person == id) break;
    }
    staff().remove_item(address_of(last));                              // the entry itself is never released
}
Henchman* Company::henchman(Person* p) {
    for (Henchman* e : items<Henchman>(staff())) if (person_of(e) == p) return e;
    return nullptr;
}

int32_t Company::available(int32_t kind) {
    int32_t n = 0;
    for (Henchman* e : items<Henchman>(staff())) {
        Person* const p = person_of(e);
        n += !p->is_dead() && (kind == kAll || int32_t(p->role()) == kind);
    }
    return n;
}
int32_t Company::available_away(int32_t kind) {
    int32_t n = 0;
    for (Henchman* e : items<Henchman>(staff())) {
        Person* const p = person_of(e);
        n += (kind == kAll || int32_t(p->role()) == kind) && p->hidden() == 1 && p->building() != headquarters() && !p->is_dead();
    }
    return n;
}
int32_t Company::idle(Role kind) {
    int32_t n = 0;
    for (Henchman* e : items<Henchman>(staff())) if (Person* const p = person_of(e); e->role == kind) n += waits_outside(p) && !p->inside();
    return n;
}
Henchman* Company::find_idle(Role kind) {
    for (Henchman* e : items<Henchman>(staff()))
        if (Person* const p = person_of(e); !p->is_dead() && e->role == kind && waits_outside(p) && !p->inside()) return e;
    return nullptr;
}
Henchman* Company::weakest_idle(Role kind) {
    Henchman* weakest = nullptr;
    int32_t health = Person::kFullHealth + 1;
    for (Henchman* e : items<Henchman>(staff())) {
        Person* const p = person_of(e);
        if (e->role == kind && waits_outside(p) && p->health() < health) { health = p->health(); weakest = e; }
    }
    return weakest;
}
int32_t Company::guards_of(Restaurant* r, Role kind) {
    int32_t n = 0;
    for (Henchman* e : items<Henchman>(staff()))
        if (e->role == kind) { Person* const p = person_of(e); n += p->job() == Job::Protect && p->partner() == r->number(); }
    return n;
}
int32_t Company::staff_inside(Restaurant* r, Role kind, Job task) {
    int32_t n = 0;
    for (Henchman* e : items<Henchman>(staff()))
        if (e->role == kind) { Person* const p = person_of(e); n += p->inside() && p->pizzeria() == r->building() && (p->job() == task || task == Job::None); }
    return n;
}
Henchman* Company::guard_of(Restaurant* r, int32_t inside) {
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != Role::Guard) continue;
        Person* const p = person_of(e);
        if (p->inside() == inside && p->job() == Job::Protect && p->partner() == r->number()) return e;
    }
    return nullptr;
}

// After training everybody of that kind is in good health and wears the clothes of the new level.
void Company::train_guards() { ++guard_level(); refresh_staff(Role::Guard); }
void Company::train_thugs() { ++thug_level(); refresh_staff(Role::Thug); }        // they always wear the same
void Company::train_gangsters() { ++gangster_level(); refresh_staff(Role::Gangster); }
void Company::refresh_staff(Role kind) {
    for (Henchman* e : items<Henchman>(staff())) {
        if (e->role != kind) continue;
        Person* const p = person_of(e);
        p->health() = Person::kFullHealth;
        if (kind != Role::Thug) p->take_weapon();
    }
}
int32_t Company::guard_training_price() {
    constexpr int32_t kPrices[kMostLevel] = {0, 20'000, 50'000};
    if (guard_level() >= kMostLevel) return 0;
    return guard_percent(leader()->talent(Talent::Guard)) * kPrices[guard_level()] / 100;
}
// The second level needs headquarters of stage 5, the third of stage 6.
int32_t Company::crime_training_price(int32_t level_now, int32_t first, int32_t second) {
    const int32_t stage = level();
    const int32_t price = level_now == 1 && stage > 4 ? first : level_now == 2 && stage > 5 ? second : 0;
    return price ? (10 - leader()->talent(Talent::Gangster)) * price * 10 / 100 : -1;
}
int32_t Company::thug_training_price() { return crime_training_price(thug_level(), 20'000, 40'000); }
int32_t Company::gangster_training_price() { return crime_training_price(gangster_level(), 30'000, 60'000); }
bool Company::buy_guard_training() {
    int32_t& dear = game().missions().dear_guard_training();
    const bool own = game().is_own(this);
    int32_t price = guard_training_price();
    if (!price) return true;
    if (own && dear) price = half_as_much_again(price);
    if (!pay(Expense::Guards, float(price), true, kAll)) return false;
    if (own && dear) --dear;
    train_guards();
    return true;
}

int32_t Company::trait(Role kind, Trait t) {
    // By level 1..3: chance of success, strength, health.
    constexpr int32_t kThug[kMostLevel][3] = {{35, 10, 50}, {70, 15, 60}, {100, 30, 70}};
    constexpr int32_t kGangster[kMostLevel][3] = {{0, 20, 60}, {0, 30, 90}, {0, 40, 120}};
    constexpr int32_t kGuard[kMostLevel][3] = {{0, 20, 100}, {0, 30, 200}, {0, 40, 300}};
    // Missions make the player's own guards and gangsters stronger or weaker, each time by half or by a tenth.
    const auto changed = [](int32_t v, int32_t better, int32_t worse) {
        for (; better > 0; --better) v = half_as_much_again(v);
        for (; worse > 0; --worse) v = v * 9 / 10;
        return v;
    };
    Missions& m = game().missions();
    switch (kind) {
    case Role::Thug: return kThug[thug_level() - 1][int(t)];
    case Role::Gangster: {
        const int32_t v = kGangster[gangster_level() - 1][int(t)];
        return t == Trait::Strength ? changed(v, m.stronger_gangsters(), m.weaker_gangsters()) : v;
    }
    case Role::Guard: {
        const int32_t v = kGuard[guard_level() - 1][int(t)];
        return t == Trait::Strength ? changed(v, m.stronger_guards(), m.weaker_guards()) :
               t == Trait::Health ? changed(v, m.healthier_guards(), m.sicklier_guards()) : v;
    }
    default: return 0;
    }
}
int32_t Company::most_staff(Role kind) {
    constexpr int32_t kGangsters[kStages] = {0, 0, 5, 10}, kThugs[kStages] = {0, 5, 10, 15}, kCouriers[kStages] = {5, 10, 15, 20};
    const int32_t stage = level() - kLowestStage;
    if (stage < 0) return 0;
    switch (kind) {
    case Role::Gangster: return kGangsters[stage];
    case Role::Thug: return kThugs[stage];
    case Role::Courier: return kCouriers[stage];
    default: return 0;
    }
}

bool Company::has_staff_at(Building* b) {
    if (!b) return false;
    const auto works_here = [&](Person* p) { return p->job() != Job::None && p->whereabouts() == b; };
    for (Henchman* e : items<Henchman>(staff())) if (works_here(person_of(e))) return true;
    for (Person* p : items<Person>(game().people())) if (p->role() == Role::Punk && p->hired_by() == number() && works_here(p)) return true;
    return false;
}
// Who of ours is at a building, and what they are doing. counts: punks, couriers, thugs, gangsters; each first outside, then inside.
// The tasks are added to a text, by name or, when there are too many, only their sort.
void Company::staff_report(Building* b, int32_t counts[8], char* tasks) {
    constexpr int kTasks = 30, kMostNames = 4;
    bool active[kTasks] = {};
    const auto count = [&](Person* p, int32_t column) {
        if (p->job() == Job::None || p->whereabouts() != b) return;
        active[int(p->job())] = true;
        if (column >= 0) ++counts[column * 2 + (p->inside() != 0)];
    };
    for (Henchman* e : items<Henchman>(staff())) {
        Person* const p = person_of(e);
        count(p, p->role() == Role::Courier ? 1 : p->role() == Role::Thug ? 2 : p->role() == Role::Gangster ? 3 : -1);
    }
    for (Person* p : items<Person>(game().people())) if (p->role() == Role::Punk && p->hired_by() == number()) count(p, 0);

    const auto is_attack = [](Job t) {
        return t == Job::BlowUpHeadquarters || t == Job::Fight || t == Job::SmashFurniture || t == Job::FrightenGuests || t == Job::PlantFireBomb
            || t == Job::BlowUpWarehouse;
    };
    int found = 0;
    bool attack = false, annoyance = false;
    for (int t = 0; t < kTasks; ++t) if (active[t]) { ++found; (is_attack(Job(t)) ? attack : annoyance) = true; }
    if (found > kMostNames) {
        std::strcat(tasks, texts()[kAttack]);
        // Annoyances without an attack are called an attack as well: a mistake of the original.
        if (attack && annoyance) { std::strcat(tasks, ","); std::strcat(tasks, texts()[kAnnoyances]); }
        return;
    }
    for (int t = 0; t < kTasks; ++t) {
        if (!active[t]) continue;
        if (const char* const name = task_name(Job(t))) std::strcat(tasks, name);
        std::strcat(tasks, ",");
    }
    tasks[std::strlen(tasks) - 1] = 0;      // the last comma. The original writes in front of a text that is empty
}
// place: a restaurant (0..19), a warehouse (20..39) or the headquarters of another company, as on its page.
bool Company::staff_report_for(Company& where, int32_t place, int32_t counts[8], char* tasks) {
    constexpr int32_t kWarehouses = 20, kHeadquarters = 40;
    Building* b = nullptr;
    if (place < kWarehouses) { if (Restaurant* const r = where.restaurants().at<Restaurant>(place)) b = r->building().get(); else return false; }
    else if (place < kHeadquarters) {
        if (Warehouse* const w = where.warehouses().at<Warehouse>(place - kWarehouses)) b = w->building().get();
        else return false;
    }
    else { b = where.headquarters().get(); if (!b) return false; }
    staff_report(b, counts, tasks);
    return true;
}

void Company::demand_protection(Restaurant* r, int32_t price, Henchman* who) {
    protection_price()[r->company()] = price;
    protection_hours()[r->company()] = 0;
    send_armed(*person_of(who), *r, Job::CollectProtectionMoney);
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
    for (Person* p : items<Person>(game().people())) {
        if (p->role() != Role::Gangster || (p->job() != Job::DemandProtectionMoney && p->job() != Job::CollectProtectionMoney)) continue;
        if (p->building()->company() != payer) continue;
        if (!home) { p->set_job(Job::CollectProtectionMoney); continue; }
        p->give_up_job();
        if (p->inside()) p->sent_away() = 1;
    }
}
} // namespace pc2::sim
