// Questions about the game that several parts ask.
#include "sim/game_queries.h"
#include <algorithm>
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/ingredient.h"
#include "sim/map.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/settings.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/warehouse.h"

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

Warehouse* warehouse_of(Game& g, int32_t company, int32_t id) {
    Company* const c = g.company_or_none(company);
    return c ? c->warehouses().at<Warehouse>(id) : nullptr;
}
List* list_rival_restaurants(Game& g) {
    List* const all = new_list();
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const rival = g.company_or_none(c);
        if (!rival || rival->number() == g.own_player_company()) continue;
        for (int32_t i = 0, n = rival->restaurants().count; i < n; ++i) all->add(rival->restaurants().at<Restaurant>(i));
    }
    return all;
}
int32_t count_restaurants(Game& g, int32_t city) {
    int32_t n = 0;
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const company = g.company_or_none(c);
        for (int32_t i = 0; company && i < company->restaurants().count; ++i) n += company->restaurants().at<Restaurant>(i)->city() == city;
    }
    return n;
}
int32_t direction_of(Game& g, int32_t sprite, int32_t furniture_type, int32_t variant) {
    auto* const type = g.furniture_types().at<FurnitureType>(furniture_type);
    return type ? type->direction_of(sprite, variant) : -1;
}
void get_end_sprites(Game& g, int32_t furniture_type, int32_t variant, int32_t& first, int32_t& last) {
    const int16_t* const sprites = g.furniture_types().at<FurnitureType>(furniture_type)->tiles(variant);
    const int16_t* end = sprites;
    while (*end != -1) ++end;
    first = *sprites;
    last = end[-1];
}

template <class Test> static int32_t count_people(Game& g, Test test) {
    int32_t n = 0;
    for (int32_t i = 0; i < g.people().count; ++i) n += test(*g.person(i));
    return n;
}
static bool works_for(Person& p, int32_t employer) { return employer == kAnyCompany || p.hired_by() == employer; }
static bool does(Person& p, Job job, Role role) { return (job == Job::None || p.job() == job) && p.role() == role && !p.is_dead(); }
int32_t count_at_work(Game& g, Job job, Role role, Building* place, int32_t employer) {
    return count_people(g, [&](Person& p) { return does(p, job, role) && p.hidden() && works_for(p, employer) && (!place || p.building().get() == place); });
}
int32_t count_on_the_way(Game& g, Job job, Role role, Building* to, int32_t employer) {
    return count_people(g, [&](Person& p) {
        return does(p, job, role) && !p.hidden() && works_for(p, employer) && (!to || p.destination().get() == p.map()->node(Graph::Footpaths, to->door()));
    });
}
static bool is_unemployed(Person& p, Role role) { return p.role() == role && !p.is_dead() && !p.inside() && p.hired_by() == -1; }
int32_t count_unemployed(Game& g, Role role) { return count_people(g, [&](Person& p) { return is_unemployed(p, role); }); }
Person* find_unemployed(Game& g, Role role) {
    for (int32_t i = 0; i < g.people().count; ++i) if (Person* const p = g.person(i); is_unemployed(*p, role)) return p;
    return nullptr;
}
Person* find_official(Game& g, int32_t office) {
    for (int32_t i = 0; i < g.people().count; ++i)
        if (Person* const p = g.person(i); p->role() == Role::Official && p->partner() == office && p->job() == Job::None && !p->inside()) return p;
    return nullptr;
}
static Person* next_applicant(Game& g, Person& from, int32_t step) {
    List all{};
    all.create(0);
    for (int32_t i = 0; i < g.people().count; ++i)
        if (Person* const p = g.person(i); !p->is_dead() && p->role() == from.role() && !p->inside() && p->hired_by() == -1) all.add(p);
    const int32_t n = all.count;
    int32_t i = 0;
    while (i < n && all.at<Person>(i) != &from) ++i;
    i += step; // n + step when he is not among them any more
    if (i < 0) i = n - 1;
    else if (step > 0 && i == n) i = 0;
    Person* const found = all.at<Person>(i);
    all.destroy();
    return found;
}
Person* applicant_before(Game& g, Person& p) { return next_applicant(g, p, -1); }
Person* applicant_after(Game& g, Person& p) { return next_applicant(g, p, 1); }
Person* find_person(Game& g, Role role, bool only_free) {
    for (int32_t i = 0; i < g.people().count; ++i)
        if (Person* const p = g.person(i); p->role() == role && (!only_free || (p->hired_by() == -1 && !p->is_dead() && !p->inside()))) return p;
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
double accepted_price(City& city, int32_t kind) {
    struct Price { int32_t per_income, base; };
    constexpr Price kPrices[] = {{3, 4}, {4, 5}, {4, 8}, {3, 8}, {7, 10}, {10, 8}, {3, 7}, {0, 12}, {10, 8}};
    const double easy = (11 - city_work_ports().settings().difficulty) * 0.5;
    if (uint32_t(kind) >= std::size(kPrices)) return easy;
    return double(city.file().income) * kPrices[kind].per_income + easy + kPrices[kind].base;
}
double floor_price(int32_t floor) {
    constexpr int32_t kPrices[] = {2'070, 2'916, 3'420, 3'960};
    return floor < 0 || floor >= int32_t(std::size(kPrices)) ? 0 : kPrices[floor];
}
double wall_price(int32_t walls) {
    constexpr int32_t kPrices[] = {576, 2'322, 1'368, 1'656};
    return walls < 0 || walls >= int32_t(std::size(kPrices)) ? 0 : kPrices[walls];
}
double empty_stock(Game& g, Stock& stock, Company& company) {
    if (!stock.delivered || !stock.grams) {
        stock.delivered = stock.grams = 0;
        return 0;
    }
    int32_t grams = 0;
    double price = 0;
    for (int32_t r = 0, n = company.recipes_on_menu(); r < n; ++r) {
        if (Recipe* const recipe = company.recipe_on_menu(r)) for (int32_t i = 0; i < kIngredients; ++i) {
            grams += recipe->amount(i);
            price += g.ingredient(i)->price() * recipe->amount(i) * 0.001;
        }
        if (r + 1 < n) price = float(price);
    }
    if (!grams) {                                           // nothing on the menu
        price = 100;
        grams = Stock::kFull;
    }
    const double worth = price / grams * stock.price * stock.grams;
    stock.delivered = stock.grams = 0;
    return worth;
}
int32_t start_money(int32_t difficulty) {
    constexpr int32_t kMoney[] = {1'000'000, 500'000, 200'000, 100'000, 75'000, 50'000, 40'000, 30'000, 25'000, 22'000, 20'000};
    return kMoney[std::min<uint32_t>(uint32_t(difficulty), std::size(kMoney) - 1)];
}
int32_t share_of_sales(Game& g, int32_t company) {
    float sales[kCompanies] = {};
    for (int32_t c = 0; c < kCompanies; ++c) if (Company* const other = g.company_or_none(c)) sales[c] = float(other->income(-1, -1, -1));
    double all = 0;
    for (const float s : sales) all += s;
    return all == 0 || sales[company] == 0 ? 0 : truncate(sales[company] * 100.0 / all);
}
bool has_rival_in_contest(Game& g) {
    for (int32_t c = 0; c < kCompanies; ++c)
        if (Company* const other = g.company_or_none(c); other && other != g.company(g.own_company()).get() && !other->contest_entry()) return true;
    return false;
}

static constexpr int32_t kFirstWarehouse = 20, kHeadquarters = 40;
static bool has_criminals_at(Game& g, Building* b) { return g.company(g.own_company())->has_staff_at(b); }
int32_t count_attack_targets(Game& g, int32_t& first_place, int32_t& first_company) {
    int32_t n = 0;
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const rival = g.company(c).get();
        if (!rival || rival == g.company(g.own_company()).get()) continue;
        const auto look_at = [&](int32_t place, Building* b) {
            if (!has_criminals_at(g, b) || n++) return;
            first_place = place;
            first_company = c;
        };
        for (int32_t i = 0, all = rival->restaurants().count; i < all; ++i) look_at(i, rival->restaurants().at<Restaurant>(i)->building().get());
        for (int32_t i = 0, all = rival->warehouses().count; i < all; ++i) look_at(kFirstWarehouse + i, rival->warehouses().at<Warehouse>(i)->building().get());
        look_at(kHeadquarters, rival->headquarters().get());
    }
    return n;
}
bool is_attack_target(Game& g, int32_t place, int32_t company) {
    Company* const rival = g.company_or_none(company);
    if (!rival || rival == g.company(g.own_company()).get()) return false;
    Building* b;
    if (place < kFirstWarehouse) {
        auto* const r = rival->restaurants().at<Restaurant>(place);
        b = r ? r->building().get() : nullptr;
    } else if (place < kHeadquarters) {
        auto* const w = rival->warehouses().at<Warehouse>(place - kFirstWarehouse);
        b = w ? w->building().get() : nullptr;
    } else b = rival->headquarters().get();
    return b && has_criminals_at(g, b);
}

uint32_t line_colour(int32_t number) {
    constexpr uint32_t kColours[] = {0x3300ff, 0xcc0000, 0x00cc00, 0x33ffff, 0xff66ff, 0xffff00, 0x0066ff, 0x990066, 0x99cc33, 0x66ff99, 0xcc6666,
                                     0x009966, 0x505214, 0x5eb2ff, 0xff9900, 0x000066, 0x660000, 0x003300, 0x00ccff, 0xc1ff00, 0x000000};
    return kColours[number];
}
const char* role_name(Role role) {
    if (role <= Role::LastGuest) return texts()[text_id::kFirstGuestGroup + int32_t(role)];
    switch (role) {
    case Role::Official: return texts()[text_id::kOfficial];
    case Role::FatMan: return texts()[text_id::kFatMan];
    case Role::Supplier: return texts()[text_id::kSupplierTitle];
    case Role::Policeman: return texts()[text_id::kPolicemanTitle];
    case Role::Cleaner: return texts()[text_id::kCleanerTitle];
    case Role::Celebrity:
    case Role::CelebrityGuest: return texts()[text_id::kCelebrityTitle];
    case Role::JobSeeker: return texts()[text_id::kJobSeekerTitle];
    case Role::Cook: return texts()[text_id::kCookTitle];
    case Role::Manager: return texts()[text_id::kManagerTitle];
    case Role::Waiter: return texts()[text_id::kWaiterTitle];
    case Role::ErrandBoy: return texts()[text_id::kErrandBoyTitle];
    case Role::Punk: return texts()[text_id::kPunkTitle];
    case Role::Guard: return texts()[text_id::kGuardTitle];
    case Role::Mayor: return texts()[text_id::kMayorTitle];
    case Role::Rat: return texts()[text_id::kRatTitle];
    case Role::Cockroach: return texts()[text_id::kCockroachTitle];
    case Role::Woodworm: return texts()[text_id::kWoodwormTitle];
    case Role::Gangster: return texts()[text_id::kGangsterTitle];
    case Role::Thug: return texts()[text_id::kThugTitle];
    case Role::Courier: return texts()[text_id::kCourierTitle];
    case Role::Exterminator: return texts()[text_id::kExterminatorTitle];
    case Role::FlyerBoy: return texts()[text_id::kFlyerBoyTitle];
    default: return "???";
    }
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
