// Where computer players open, enlarge and close restaurants, warehouses and headquarters.
#include <algorithm>
#include <cmath>
#include <format>
#include "sim/building.h"
#include "sim/settings.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/new_list.h"
#include "sim/rival_mind_state.h"
#include "sim/rival_news.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/warehouse.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kAsItIs = -1;
constexpr double kNeighbourhood = 400;
constexpr int32_t kNobody = -1;

struct Offset { int32_t x, y; };
Offset offset(Building& from, Building& to) {
    return {to.x() - from.x(), to.y() - from.y()};
}
double length(int32_t x, int32_t y) { return std::sqrt(double(x * x + y * y)); }

// Buildings in the order of the list, one chosen from every few.
template <class Visit> void sample(const List& buildings, int32_t of_each, Visit visit) {
    for (int32_t i = 0, count = buildings.count / of_each; i < count; ++i)
        if (Building* const b = buildings.at<Building>(int32_t(random().in_range(i * of_each, uint32_t((i + 1) * of_each))))) visit(*b);
}
// Ends the offers for a building that somebody gets for nothing at the start.
void take_off_market(Building& b) { b.for_rent() = b.for_sale() = 0; }

struct LockedGame {
    LockedGame() { game().lock(false); }
    ~LockedGame() { game().unlock(); }
    LockedGame(const LockedGame&) = delete;
};
} // namespace

// Income less expenses of the days since the opening, the last one first.
int32_t Rivals::last_profits(Restaurant& r, int32_t& sum, int32_t* each, int32_t most) {
    sum = 0;
    std::fill_n(each, most, 0);
    int32_t count = 0;
    for (int32_t day = game().quarter() - 1; day >= 0 && day >= r.opened_on() && count < most; --day) {
        each[count] = truncate(r.income(kAll, kAll, day)) - truncate(r.expenses(kAll, kAll, day));
        sum += each[count++];
    }
    return count;
}
// Wages of all restaurants and rents of all warehouses. Of the restaurants' rents only the last one is counted.
int32_t Rivals::daily_costs(int32_t company) {
    Company& c = *game().company_or_none(company);
    int32_t wages = 0, rents = 0, last_rent = 0;
    for (int32_t i = 0, count = c.restaurants().count; i < count; ++i) {
        Restaurant* const r = c.restaurants().at<Restaurant>(i);
        if (!r) continue;
        for (int32_t n = 0, staff = r->staff().count; n < staff; ++n) if (Employee* const e = r->staff().at<Shift>(n)->employee.get()) wages += e->wage();
        last_rent = r->rent();
    }
    for (int32_t i = 0, count = c.warehouses().count; i < count; ++i) if (Warehouse* const w = c.warehouses().at<Warehouse>(i); w && !w->is_built())
        rents += w->rent();
    return last_rent + rents + wages;
}

// Guests who would come to a new restaurant; fewer beside others. 0 for places that were not worth it.
int32_t Rivals::site_value(int32_t player, City& city, Building& b) {
    constexpr int32_t kRadius = 140, kEnough = 20, kDistancePerMissing = 20;
    Game& g = game();
    Rival& r = rival(player);
    if (r.exists() && std::ranges::contains(r.given_up()[city.number()], city.position_of(&b))) return 0;
    int32_t value = city.guests_near(b, kRadius);
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = g.company_or_none(i);
        for (int32_t n = 0; c && n < c->restaurants().count; ++n) {
            Restaurant* const other = c->restaurants().at<Restaurant>(n);
            if (!other) continue;
            const Offset o = offset(b, *other->building());
            const double distance = length(o.x >> 1, o.y);
            if (!(distance < kNeighbourhood)) continue;
            if (other->company() == r.company_number()) value = truncate(distance * (1 / kNeighbourhood) * value);
            else if (const int32_t own = r.company()->restaurants().count; own < 2 || distance < (kEnough - own) * kDistancePerMissing) value >>= 3;
        }
    }
    return value;
}
// Where most guests are near: all empty restaurants, or one of sixteen buildings that can be bought.
Building* Rivals::best_restaurant_site(int32_t player, City& city, bool for_sale, int32_t& guests) {
    constexpr int32_t kOfEach = 16;
    guests = 0;
    Building* best = nullptr;
    const auto judge = [&](Building& b) { if (const int32_t value = site_value(player, city, b); value > guests) { guests = value; best = &b; } };
    const WorkList buildings(for_sale ? city.buildings_of(BuildingType::Any, nullptr, true) : city.empty_restaurants());
    if (for_sale) sample(*buildings, kOfEach, judge);
    else for (int32_t i = 0; i < buildings->count; ++i) if (Building* const b = buildings->at<Building>(i)) judge(*b);
    return guests > 0 ? best : nullptr;
}
// Near the own restaurants, most of all near those that earn much.
Building* Rivals::best_police_site(int32_t player, City& city) {
    constexpr int32_t kOfEach = 8, kAttempts = 10, kPerRestaurant = 1'000, kDays = 4;
    Company& c = *rival(player).company();
    const WorkList buildings(city.buildings_of(BuildingType::Residence, nullptr, true));
    Building* best = nullptr;
    int32_t most = 0, value = 0;
    for (int attempt = 0; attempt < kAttempts && value < 1; ++attempt) sample(*buildings, kOfEach, [&](Building& b) {
        value = 0;
        for (int32_t i = 0; i < c.restaurants().count; ++i) {
            Restaurant& r = *c.restaurants().at<Restaurant>(i);
            const Offset o = offset(b, *r.building());
            const double distance = length(o.x, o.y);
            if (!(distance < kNeighbourhood)) continue;
            int32_t sum, each[kDays];
            last_profits(r, sum, each, kDays);
            value += truncate((kNeighbourhood - distance) * sum) + kPerRestaurant;
        }
        if (value > most) { most = value; best = &b; }
    });
    return best;
}
// Far from the other stations.
Building* Rivals::random_police_site(City& city) {
    constexpr int32_t kOfEach = 8, kAttempts = 10, kFar = 1'000, kBase = 4'000;
    List* const houses = city.buildings_of(BuildingType::Residence, nullptr, true);
    List* const stations = city.buildings_of(BuildingType::Police, nullptr, false);
    Building* best = nullptr;
    int32_t most = 0, value = 0;
    for (int attempt = 0; attempt < kAttempts && value < 1; ++attempt) sample(*houses, kOfEach, [&](Building& b) {
        value = (random().next() & 63) + kBase;
        for (int32_t i = 0; i < stations->count; ++i) {
            const Offset o = offset(b, *stations->at<Building>(i));
            if (const int32_t distance = truncate(length(o.x, o.y)); distance < kFar) value += distance - kFar;
        }
        if (value > most) { most = value; best = &b; }
    });
    delete_list(houses);
    delete_list(stations);
    return best;
}
// One of eight buildings. After eight attempts one without a station will do.
Building* Rivals::cheapest_site(int32_t company, City& city, bool with_station) {
    constexpr int32_t kOfEach = 8, kAttempts = 10, kPatience = 8;
    const WorkList buildings(city.buildings_of(BuildingType::Any, nullptr, true));
    Building* best = nullptr;
    int32_t price = 0;
    for (int attempt = 0; attempt < kAttempts && !price; ++attempt) {
        if (attempt == kPatience) with_station = false;
        sample(*buildings, kOfEach, [&](Building& b) {
            const City::Quote q = city.quote(b, Work::Restaurant, company);
            if ((with_station && !q.has_station) || !q.price || (price && q.price >= price)) return;
            price = q.price;
            best = &b;
        });
    }
    return best;
}
Building* Rivals::cheapest_warehouse(int32_t company, City& city) {
    const WorkList buildings(city.buildings_of(BuildingType::EmptyWarehouse, nullptr, false));
    Building* best = nullptr;
    int32_t least = 0;
    for (int32_t i = 0, count = buildings->count; i < count; ++i) {
        Building* const b = buildings->at<Building>(i);
        if (!b) continue;
        const City::Quote q = city.quote(*b, Work::Warehouse, company);
        if (!q.rent) continue;
        const int32_t rent = q.has_station ? q.rent >> 1 : q.rent;
        if (least && rent >= least) continue;
        least = rent;
        best = b;
    }
    return best;
}

Outcome Rivals::buy_restaurant(int32_t player) {
    constexpr int32_t kDays = 4, kReservePerSize = 20'000;
    Rival& r = rival(player);
    Company& c = *r.company();
    const int32_t count = c.restaurants().count, cash = r.cash();
    if (count >= kMostRestaurants) return Outcome::Done;
    int32_t building = 0, losing = 0;           // restaurants under construction, and those that earn less than the average costs
    if (count > 0) {
        const int32_t costs = daily_costs(r.company_number());
        int32_t left = cash - costs;
        for (int32_t i = 0; i < count; ++i) {
            Restaurant* const place = c.restaurants().at<Restaurant>(i);
            if (!place) continue;
            if (place->building()->hours_of_work()) ++building;
            left -= (place->size() + 1) * kReservePerSize;
            int32_t sum, each[kDays];
            last_profits(*place, sum, each, kDays);
            if (sum - costs / count < 0) ++losing;
        }
        if (building > 0 || left < 0) return Outcome::Done;
        if (count > 1 && ((count < 4 && losing > 0) || losing > 1)) return Outcome::Done;
        give_up_worst(player);
    }

    City& city = game().played_city();
    struct Offer { Building* building; int32_t guests, rent, price; };
    const auto look_for = [&](bool for_sale) {
        Offer o{};
        o.building = best_restaurant_site(player, city, for_sale, o.guests);
        if (o.building) { const City::Quote q = city.quote(*o.building, Work::Restaurant, r.company_number()); o.rent = q.rent; o.price = q.price; }
        return o;
    };
    const Offer to_rent = look_for(false);
    Offer to_buy = look_for(true);
    if (to_buy.price > cash) to_buy.building = nullptr;
    if (!to_rent.building && !to_buy.building) return Outcome::TryAgain;
    // Better buy when that brings more than twice the guests and leaves half of the money. The original compares with the rent here.
    const bool buys = !to_rent.building || (to_buy.building && to_buy.guests > to_rent.guests * 2 && cash > to_buy.rent * 2);
    const Offer& o = buys ? to_buy : to_rent;
    bribe_mayor(player);
    take_site(player, *o.building, o.rent, o.price, buys);
    return Outcome::Done;
}
// Opens a restaurant and pays for it. Null: somebody was faster.
Restaurant* Rivals::take_site(int32_t player, Building& b, int32_t rent, int32_t price, bool buys) {
    constexpr float kRentAfterPurchase = 200;   // for each step of size
    City& city = game().played_city();
    const int32_t size = b.looks_like_empty_restaurant() ? (b.sprite() - building_sprite::kEmptyRestaurant) >> 2 : 0;
    const int32_t id = open_restaurant(city.number(), b, player, size, !buys);
    if (id < 0) return nullptr;
    Restaurant& place = *rival(player).company()->restaurants().at<Restaurant>(id);
    place.bought() = buys;
    if (buys) {
        place.rent() = truncate(double(size + 1) * city.price_level() * kRentAfterPurchase);
        b.price() = price;
        place.spend(int(Expense::Building), float(price), false, kAll);
    } else {
        place.rent() = rent;
        place.spend(int(Expense::Rent), float(rent), false, kAll);
    }
    return &place;
}
// Meant to close the worst of at least ten restaurants. The original compares the wrong number, which is never more than 3, with ten.
bool Rivals::give_up_worst(int32_t) { return false; }

// For the start of a game: without payment and at once, with furniture and staff.
bool Rivals::give_first_restaurant(int32_t player, int32_t size, bool buy, int32_t style) {
    Game& g = game();
    City* const city = g.cities().at<City>(g.current_city());
    if (!city) return false;
    Rival& r = rival(player);
    Company& c = *r.company();
    int32_t guests;
    Building* const b = best_restaurant_site(player, *city, buy, guests);
    if (!b) return false;
    if (size == -1) size = 0;
    const City::Quote q = city->quote(*b, Work::Restaurant, r.company_number());
    Restaurant& place = *c.restaurants().at<Restaurant>(open_restaurant(city->number(), *b, player, size, true));
    place.bought() = buy;
    place.rent() = buy ? q.rent >> 2 : q.rent;
    if (buy) b->price() = q.price;
    furnish(player, place, {.style = style});
    improve_staff(place);
    return true;
}

int32_t Rivals::open_restaurant(int32_t city_number, Building& b, int32_t player, int32_t size, bool finished) {
    constexpr uint32_t kBytes = 0x1a3c;
    Game& g = game();
    City& city = *g.city(city_number);
    Rival& self = rival(player);
    const int32_t company = self.company_number();
    {
        const LockedGame lock;
        if (b.company() != kNobody && b.company() != company) return -1;    // somebody was faster
        take_off_market(b);
        city.set_owner(b, company);
    }
    Company& own = *g.company_or_none(company);
    step_aside(true);
    auto* const place = static_cast<Restaurant*>(host().allocate(kBytes));
    place->construct(size, company, city_number);
    step_aside(false);
    int32_t id;
    {
        const LockedGame lock;
        place->choose_name();
        place->style() = 0;
        place->move_into(&b);
        id = own.add_restaurant(place);
        place->number() = id;
        b.premises() = id;
        const int32_t sprite = b.sprite_from(building_sprite::of_size(building_sprite::kRestaurant, size));
        city.start_work(b, finished ? Work::Change : Work::Restaurant, company, BuildingType::Restaurant, sprite);
        if (finished) take_off_market(b);
        place->check_all();
    }
    if (self.is_computer()) enlarge_if_worthwhile(*place, nullptr);
    city.map()->changed() = 1;
    if (game().main_window()) {
        tell_window(game().main_window(), kRestaurantsHaveChanged, 1);
        if (company == g.own_player_company() && !g.shown_restaurant()) {
            g.shown_restaurant() = place;
            window_ports().sound().choose_music();
        }
    }
    tell_window(game().page(), kRestaurantsHaveChanged, 1);
    if (self.exists()) for (const Plan p : {Plan::CheckStores, Plan::ImproveStaff, Plan::Furnish, Plan::InventRecipe}) intend(player, p, id, -1);
    if (!self.is_computer() && own.restaurants().count == 2 && !own.warehouses().count) suggest_warehouse();
    return id;
}
int32_t Rivals::open_warehouse(int32_t city_number, Building& b, int32_t company, int32_t level, bool finished) {
    Game& g = game();
    City& city = *g.city(city_number);
    Company& c = *g.company_or_none(company);
    Warehouse* w;
    int32_t id;
    {
        const LockedGame lock;
        const int32_t sprite = b.sprite_from(building_sprite::of_size(building_sprite::kWarehouse, level));
        city.start_work(b, finished ? Work::Change : Work::Warehouse, company, BuildingType::Warehouse, sprite);
        city.map()->changed() = 1;
        b.for_rent() = 0;
        w = static_cast<Warehouse*>(host().allocate(Warehouse::kBytes));
        w->create();
        id = c.warehouses().add(w);
        b.premises() = id;
        *std::format_to_n(w->name(), Warehouse::kNameBytes - 1, "{} {}", city.file().name, city.warehouses_built()).out = 0;
        w->company() = company;
        w->city() = city_number;
        w->level() = level;
        w->building() = &b;
        ++city.warehouses_built();
        tell_window(game().page(), kRestaurantsHaveChanged, 1);
    }
    const City::Quote q = city.quote(b, Work::Warehouse, company);
    w->is_built() = !finished;
    if (finished) {
        w->rent() = q.rent;
        w->pay_rent();
    } else {
        w->rent() = 0;
        c.pay(Expense::Building, float(q.price), false, kAll);
    }
    return id;
}

void Rivals::change(Restaurant& r, Restaurant::Change change) {
    constexpr int32_t kRestaurantsClosed = 7;   // a goal of a campaign
    if (change == Restaurant::Hold) game().player(0)->tasks()->set_progress(kRestaurantsClosed, 1);
    r.request_change(change);
}
// Closes a restaurant and remembers the place as a bad one. New ones get some time.
void Rivals::give_up(Restaurant& r, bool at_once) {
    constexpr int32_t kProbation = 2;
    Game& g = game();
    if (!at_once && g.quarter() - r.opened_on() < kProbation) return;
    int32_t (&places)[Rival::kRemembered] = rival_of(*g.company_or_none(r.company())).given_up()[r.city()];
    std::copy_backward(places, places + Rival::kRemembered - 1, places + Rival::kRemembered);
    places[0] = g.city(r.city())->position_of(r.building().get());
    change(r, Restaurant::Hold);
    r.forget_reports();
}
void Rivals::close_down(Company& c) {
    constexpr int32_t kRivalsRuined = 0x13, kOnlyOne = 0x19;    // goals of a campaign
    Game& g = game();
    Rival& r = rival_of(c);
    const int32_t number = c.number();
    r.has_lost() = 1;
    const bool was_paused = is_paused(), own_thread = host().thread_id() == thread();
    if (!own_thread && !was_paused) stop_thinking();
    r.forget_intentions();
    const bool is_new = r.state() != Plan::CloseDown;
    r.state() = Plan::CloseDown;
    if (!own_thread && !was_paused) go_on_thinking();
    if (is_new) tell_company_lost(c, number == g.own_player_company());
    for (int32_t i = c.warehouses().count; i-- > 0;) if (Warehouse* const w = c.warehouses().at<Warehouse>(i)) game().remove_warehouse(*w);
    for (int32_t i = c.restaurants().count; i-- > 0;) if (Restaurant* const place = c.restaurants().at<Restaurant>(i)) give_up(*place, true);
    c.go_bankrupt(false);
    c.money() = 0;
    if (g.is_own(&c)) return;
    game().player(0)->tasks()->add_progress(kRivalsRuined);
    game().player(0)->tasks()->add_progress(kOnlyOne);
}

// Larger rooms when they would reach more guests, or when there are many and they bring money.
Outcome Rivals::enlarge_if_worthwhile(Restaurant& r, SlotReport* reports) {
    constexpr int32_t kLargest = 2, kReachAfter = 170, kDays = 2, kManyGuests = 9, kGoodProfit = 30'000;
    constexpr float kMuchMore = 1.4f;
    Game& g = game();
    Company& c = *g.company_or_none(r.company());
    if (!rival_of(c).is_computer() || mind_decides(c.player()) || c.level() < 1 || r.size() == kLargest || r.building()->hours_of_work() || r.pending_change())
        return Outcome::Done;
    const int32_t radius = r.building()->advertising_radius();
    City& city = g.played_city();
    const int32_t now = city.guests_near(*r.building(), radius - 10), then = city.guests_near(*r.building(), kReachAfter);
    if (then > truncate(double(now) * kMuchMore)) { enlarge(r); return Outcome::Done; }
    if (!reports) return Outcome::Done;
    int32_t no_seat = 0;
    for (int i = 0; i < kSlots; ++i) no_seat += reports[i].no_seat;
    int32_t sum, each[kDays];
    if (no_seat < kManyGuests || last_profits(r, sum, each, kDays) < kDays || sum < kGoodProfit) return Outcome::Done;
    enlarge(r);
    return Outcome::Done;
}
void Rivals::enlarge(Restaurant& r) {
    game().company_or_none(r.company())->pay(Expense::Building, float(game().played_city().extension_cost(Work::Restaurant, r.size())), false, kAll);
    change(r, Restaurant::Enlarge);
}
// More ovens when there are fewer than one for two cooks.
void Rivals::enlarge_if_crowded(Restaurant& r) {
    constexpr int kSlotsOfShift = 3;
    int32_t cooks[kSlots]{};
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        const Shift& s = *r.staff().at<Shift>(i);
        if (s.employee->profession() == Profession::Cook) for (int n = 0; n < kSlotsOfShift; ++n) ++cooks[(s.slot + n) & (kSlots - 1)];
    }
    if (r.count_furniture(uint32_t(FurnitureKind::Oven)) < std::ranges::max(cooks) / 2) r.request_change(Restaurant::FurnishBySize);
}

Outcome Rivals::check_headquarters(int32_t player) {
    constexpr int32_t kMostLevel = 6;
    Game& g = game();
    Rival& r = rival(player);
    const int32_t company = r.company_number(), cash = r.cash();
    Company& c = *g.company_or_none(company);
    Building* const headquarters = c.headquarters().get();
    if (headquarters && headquarters->hours_of_work()) return Outcome::Done;
    const int32_t count = g.company_count();
    if (count < 2) return Outcome::Done;
    int32_t highest = 0;                        // of the others
    for (int32_t i = 0; i < count; ++i) if (Company* const other = g.company_or_none(i); other != &c) highest = std::max(highest, other->level());
    const int32_t level = c.level();
    City& city = g.played_city();
    if (level == city_work_ports().settings().most_headquarters) return Outcome::Done;
    if (headquarters && level) {
        if (level < 0 || level > kMostLevel) return Outcome::Done;
        const int32_t price = city.extension_cost(Work::Headquarters, level);
        // Bold or angry players need less left over; everybody hurries who falls behind.
        int32_t wanted = truncate(((100 - std::max(r.boldness(), r.anger())) * 6 * 0.01 + 1) * price);
        if (level + 1 < highest) wanted = truncate(wanted * 0.5);
        if (wanted > cash) return Outcome::NoMoney;
        extend_headquarters(c, price, wanted);
        return Outcome::Done;
    }
    Building* const site = cheapest_site(c.number(), city, false);
    if (!site) return Outcome::TryAgain;
    const int32_t price = city.quote(*site, Work::Headquarters, company).price;
    if ((highest > 1 ? truncate(price * 1.1) : price * 2) > cash) return Outcome::NoMoney;
    found_headquarters(c, *site, price);
    return Outcome::Done;
}
void Rivals::extend_headquarters(Company& c, int32_t price, int32_t value) {
    c.pay(Expense::Headquarters, float(price), false, kAll);
    c.headquarters()->price() = value;
    game().played_city().start_work(*c.headquarters(), Work::Headquarters, c.number(), BuildingType::Any, kAsItIs);
}
void Rivals::found_headquarters(Company& c, Building& site, int32_t price) {
    c.pay(Expense::Headquarters, float(price), false, kAll);
    build_headquarters(c.number(), game().played_city(), site, 0, false);
    site.price() = price;
}
void Rivals::give_headquarters(Company& c, City& city, int32_t level) {
    if (c.level()) return;
    Building* const site = cheapest_site(c.number(), city, false);
    if (!site) return;
    build_headquarters(c.number(), city, *site, level, true);
    city.headquarters_level()[c.number()] = level;
}
void Rivals::build_headquarters(int32_t company, City& city, Building& site, int32_t level, bool finished) {
    const LockedGame lock;
    const int32_t sprite = site.sprite_from(building_sprite::of_size(building_sprite::kHeadquarters, level - 1)); // levels begin at 1; 0: not finished
    city.start_work(site, finished ? Work::Change : Work::Headquarters, company, BuildingType::Headquarters, sprite);
    city.map()->changed() = 1;
    take_off_market(site);
    game().company_or_none(company)->headquarters() = &site;
}

Outcome Rivals::check_stores(int32_t player) {
    constexpr int32_t kUsualFreshness = 675, kSuppliers = 4;
    constexpr int32_t kWantedFreshness[] = {350, 580, 720, 1000};       // by style
    Game& g = game();
    Company& own = *rival(player).company();
    int32_t sum = 0;
    for (int32_t i = 0; i < own.restaurants().count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (!r) continue;
        supply(player, *r);
        if (uint32_t(r->style()) < std::size(kWantedFreshness)) sum += kWantedFreshness[r->style()];
    }
    const int32_t wanted = own.restaurants().count > 0 ? sum / own.restaurants().count : kUsualFreshness;
    Company& c = *g.company_or_none(rival(player).company_number());
    Warehouse* const w = c.warehouses().at<Warehouse>(0);
    if (!w) return Outcome::Done;
    City& city = *g.city(w->city());
    int32_t best = 0, best_value = 0;
    for (int32_t i = 0; i < kSuppliers; ++i) {
        Supplier& s = city.suppliers()[i];
        double value = 1000 / (c.ingredient_price(city, &s) + 1);
        if (s.freshness < wanted) value = value * s.freshness / wanted;
        if (const int32_t v = truncate(value); i == 0 || v > best_value) { best_value = v; best = i; }
    }
    w->choose_supplier(best);
    return Outcome::Done;
}
// One warehouse has to be enough. It grows with the number of restaurants.
Outcome Rivals::supply(int32_t player, Restaurant& restaurant) {
    constexpr int32_t kRestaurantsPerLevel = 4, kMostLevel = 2;
    constexpr float kRentAfterPurchase = 200;
    Game& g = game();
    const int32_t company = rival(player).company_number();
    Company& c = *g.company_or_none(company);
    if (c.warehouses().count > 0) {
        if (Warehouse* const w = c.warehouses().at<Warehouse>(0)) {
            Building& b = *w->building();
            if (w->level() < std::min(c.restaurants().count >> 2, kMostLevel) && !b.hours_of_work()) {
                static_assert(kRestaurantsPerLevel == 1 << 2);
                City& city = *g.city(b.city());
                const int32_t price = city.extension_cost(Work::Warehouse, w->level());
                if (c.pay(Expense::Building, float(price), true, kAll)) {
                    b.price() = price;
                    city.start_work(b, Work::Warehouse, company, BuildingType::Any, kAsItIs);
                }
            }
            if (w->fill_percent() > 0) c.supply_from(&restaurant, w);
        }
    } else {
        const int32_t city_number = restaurant.city();
        City& city = *g.city(city_number);
        Building* b = cheapest_warehouse(company, city);
        const bool rents = b;
        if (!b) b = cheapest_site(company, city, true);
        if (!b) return Outcome::TryAgain;
        const City::Quote q = city.quote(*b, Work::Warehouse, company);
        Warehouse& w = *c.warehouses().at<Warehouse>(open_warehouse(city_number, *b, company, 0, rents));
        // Paid once more: open_warehouse() has already done it.
        w.is_built() = !rents;
        w.rent() = rents ? q.rent : truncate(double(city.price_level()) * kRentAfterPurchase);
        if (rents) c.pay(Expense::WarehouseRent, float(q.rent), false, kAll);
        else c.pay(Expense::Building, float(q.price), false, kAll);
    }
    restaurant.warnings() |= Restaurant::StoreChecked;
    return Outcome::Done;
}

// Police stations keep criminals away. The more there are the more anger and money it takes.
Outcome Rivals::improve_security(int32_t player) {
    City& city = game().played_city();
    const int32_t stations = city.count(BuildingType::Police);
    if (stations >= kMostStations) return Outcome::Done;
    Rival& r = rival(player);
    Company& c = *r.company();
    const double cash = c.money();
    if (r.anger() <= r.boldness() * (stations + 1)) return Outcome::Done;
    Building* const site = best_police_site(player, city);
    if (!site) return Outcome::Done;
    const int32_t price = city.quote(*site, Work::PoliceStation, r.company_number()).price;
    if ((stations * 3 + 1) * price <= truncate(cash)) return Outcome::Done;     // the original has this test the wrong way round
    build_police_station(c, *site, price);
    return Outcome::Done;
}
bool Rivals::build_police_station(Company& c, Building& site, int32_t price) {
    if (!c.pay(Expense::Building, float(price), true, kAll)) return false;
    site.price() = price;
    game().played_city().start_work(site, Work::PoliceStation, c.number(), BuildingType::Any, kAsItIs);
    return true;
}
void Rivals::place_police(int32_t count) {
    Game& g = game();
    City& city = g.played_city();
    const int32_t companies = g.company_count();
    for (; count > 0 && city.count(BuildingType::Police) < kMostStations; --count) {
        const int32_t company = int32_t(random().in_range(0, uint32_t(companies - 1)));     // whose prices count
        Building* const site = random_police_site(city);
        if (!site) return;
        site->price() = city.quote(*site, Work::PoliceStation, company).price;
        city.start_work(*site, Work::Change, company, BuildingType::Police, site->sprite_from(building_sprite::kPolice));
        take_off_market(*site);
    }
}
} // namespace pc2::sim
