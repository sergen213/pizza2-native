#include "sim/game_queries.h"
#include <algorithm>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/map.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"

namespace pc2::sim {
FurnitureType* find_furniture_type(Game& g, int32_t kind, int32_t style, uint32_t grade, int32_t* position) {
    const List& types = g.furniture_types();
    for (int32_t i = 0; i < types.count; ++i) {
        auto* const t = types.at<FurnitureType>(i);
        if (t->kind() != kind || t->style() != style || t->grade() != grade) continue;
        if (position) *position = i;
        return t;
    }
    return nullptr;
}
Restaurant* restaurant_of(Game& g, int32_t company, int32_t id) { return g.restaurant(company, id); }

template <class Test> static int32_t count_people(Game& g, Test test) {
    int32_t n = 0;
    for (int32_t i = 0; i < g.people().count; ++i) n += test(*g.person(i));
    return n;
}
static bool works_for(Person& p, int32_t employer) { return employer == kAnyCompany || p.hired_by() == employer; }
static bool does(Person& p, Job job, Role role) { return (job == Job::None || p.job() == job) && p.role() == role && !p.is_outside(); }
int32_t count_at_work(Game& g, Job job, Role role, Building* place, int32_t employer) {
    return count_people(g, [&](Person& p) { return does(p, job, role) && p.waits_for_shift() && works_for(p, employer) && (!place || p.building().get() == place); });
}
int32_t count_on_the_way(Game& g, Job job, Role role, Building* to, int32_t employer) {
    return count_people(g, [&](Person& p) {
        return does(p, job, role) && !p.waits_for_shift() && works_for(p, employer) && (!to || p.destination().get() == p.map()->node(Graph::Footpaths, to->door()));
    });
}
static bool is_unemployed(Person& p, Role role) { return p.role() == role && !p.is_outside() && !p.inside() && p.hired_by() == -1; }
int32_t count_unemployed(Game& g, Role role) { return count_people(g, [&](Person& p) { return is_unemployed(p, role); }); }
Person* find_unemployed(Game& g, Role role) {
    for (int32_t i = 0; i < g.people().count; ++i) if (Person* const p = g.person(i); is_unemployed(*p, role)) return p;
    return nullptr;
}
Person* find_person(Game& g, Role role, bool only_free) {
    for (int32_t i = 0; i < g.people().count; ++i)
        if (Person* const p = g.person(i); p->role() == role && (!only_free || (p->hired_by() == -1 && !p->is_outside() && !p->inside()))) return p;
    return nullptr;
}
int32_t company_of_player(Game& g, int32_t player) {
    Player* const p = g.player(player).get();
    return p ? p->company() : -1;
}
int32_t satisfaction(Game& g, int32_t guest_group, int32_t quality) {
    constexpr int32_t kWanted[kGuestGroups] = {20, 30, 40, 50, 90, 95, 80, 70};
    const int32_t missing = kWanted[guest_group] - quality;
    if (missing <= 0) return 100;
    // How much the city cares for comfort, not for quality.
    return std::max(100 - truncate(double(missing) * g.played_city().file().comfort * 3), 0);
}
bool may_be_attacked(Game& g, Building* building, Person* guard) {
    if (!building && !guard) return false;
    Company* const other = g.company_or_none(guard ? g.staff().at<Employee>(guard->employee())->company() : building->company());
    if (!other || g.company(g.own_company())->protects()[other->number()]) return false;
    return !other->protects()[g.own_player_company()];
}

static int32_t next_restaurant(Game& g, int32_t id, bool largest_too, int32_t step) {
    const List& all = g.company(g.own_company())->restaurants();
    int32_t position = all.position_of(all.find(id));
    for (int32_t tried = 0;;) {
        position += step;
        if (position < 0) position = all.count - 1;
        else if (position >= all.count) position = 0;
        auto& r = *all.at<Restaurant>(position);
        if (largest_too || r.size() < 2) return r.number();
        if (++tried >= all.count) return 0;
    }
}
int32_t restaurant_before(Game& g, int32_t id, bool largest_too) { return next_restaurant(g, id, largest_too, -1); }
int32_t restaurant_after(Game& g, int32_t id, bool largest_too) { return next_restaurant(g, id, largest_too, 1); }
} // namespace pc2::sim
