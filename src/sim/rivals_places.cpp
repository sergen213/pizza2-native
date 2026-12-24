#include <algorithm>
#include <cmath>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/new_list.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace {
constexpr int32_t kAnyBuilding = -1, kAsItIs = -1;
constexpr double kNeighbourhood = 400;
constexpr int32_t kNobody = -1;

struct Offset { int32_t x, y; };
Offset offset(Building& from, Building& to) {
    RivalPorts& ports = rival_ports();
    return {ports.x_of(to) - ports.x_of(from), ports.y_of(to) - ports.y_of(from)};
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
    LockedGame() { rival_ports().lock_game(); }
    ~LockedGame() { rival_ports().unlock_game(); }
    LockedGame(const LockedGame&) = delete;
};
} // namespace

// Income less expenses of the days since the opening, the last one first.
int32_t Rivals::last_profits(Restaurant& r, int32_t& sum, int32_t* each, int32_t most) {
    sum = 0;
    std::fill_n(each, most, 0);
    int32_t count = 0;
    for (int32_t day = game().quarter() - 1; day >= 0 && day >= r.opened_on() && count < most; --day) {
        each[count] = truncate(rival_ports().income(r, day)) - truncate(rival_ports().expenses(r, day));
        sum += each[count++];
    }
    return count;
}
// Wages of all restaurants and rents of all warehouses. Of the restaurants' rents only the last one is counted.
int32_t Rivals::daily_costs(int32_t company) {
    Company& c = *game().company(company);
    int32_t wages = 0, rents = 0, last_rent = 0;
    for (int32_t i = 0, count = c.restaurants().count; i < count; ++i) {
        Restaurant* const r = c.restaurants().at<Restaurant>(i);
        if (!r) continue;
        for (int32_t n = 0, staff = r->staff().count; n < staff; ++n) if (Employee* const e = r->staff().at<Shift>(n)->employee.get()) wages += e->wage();
        last_rent = r->rent();
    }
    for (int32_t i = 0, count = c.warehouses().count; i < count; ++i) if (Warehouse* const w = c.warehouses().at<Warehouse>(i); w && !w->is_built()) rents += w->rent();
    return last_rent + rents + wages;
}

// Where most guests are near: all empty restaurants, or one of sixteen buildings that can be bought.
Building* Rivals::best_restaurant_site(int32_t player, City& city, bool for_sale, int32_t& guests) {
    constexpr int32_t kOfEach = 16, kRadius = 140, kEnough = 20, kDistancePerMissing = 20;
    Game& g = game();
    Rival& r = rival(player);
    RivalPorts& ports = rival_ports();
    guests = 0;
    Building* best = nullptr;
    const auto judge = [&](Building& b) {
        if (r.exists() && std::ranges::contains(r.given_up()[city.number()], ports.position_of(city, b))) return;
        int32_t value = ports.guests_near(city, b, kRadius);
        for (int32_t i = 0; i < Game::kCompanies; ++i) {
            Company* const c = g.company(i);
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
        if (value > guests) { guests = value; best = &b; }
    };
    const WorkList buildings(for_sale ? ports.buildings_of(city, kAnyBuilding, true) : ports.empty_restaurants(city));
    if (for_sale) sample(*buildings, kOfEach, judge);
    else for (int32_t i = 0; i < buildings->count; ++i) if (Building* const b = buildings->at<Building>(i)) judge(*b);
    return guests > 0 ? best : nullptr;
}
// Near the own restaurants, most of all near those that earn much.
Building* Rivals::best_police_site(int32_t player, City& city) {
    constexpr int32_t kOfEach = 8, kAttempts = 10, kPerRestaurant = 1'000, kDays = 4;
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    const WorkList buildings(ports.buildings_of(city, int32_t(BuildingType::Residence), true));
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
    RivalPorts& ports = rival_ports();
    List* const houses = ports.buildings_of(city, int32_t(BuildingType::Residence), true);
    List* const stations = ports.buildings_of(city, int32_t(BuildingType::Police), false);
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
    RivalPorts& ports = rival_ports();
    const WorkList buildings(ports.buildings_of(city, kAnyBuilding, true));
    Building* best = nullptr;
    int32_t price = 0;
    for (int attempt = 0; attempt < kAttempts && !price; ++attempt) {
        if (attempt == kPatience) with_station = false;
        sample(*buildings, kOfEach, [&](Building& b) {
            const RivalPorts::Quote q = ports.quote(city, b, Work::Restaurant, company);
            if ((with_station && !q.has_station) || !q.price || (price && q.price >= price)) return;
            price = q.price;
            best = &b;
        });
    }
    return best;
}
Building* Rivals::cheapest_warehouse(int32_t company, City& city) {
    RivalPorts& ports = rival_ports();
    const WorkList buildings(ports.buildings_of(city, int32_t(BuildingType::EmptyWarehouse), false));
    Building* best = nullptr;
    int32_t least = 0;
    for (int32_t i = 0, count = buildings->count; i < count; ++i) {
        Building* const b = buildings->at<Building>(i);
        if (!b) continue;
        const RivalPorts::Quote q = ports.quote(city, *b, Work::Warehouse, company);
        if (!q.rent) continue;
        const int32_t rent = q.has_station ? q.rent >> 1 : q.rent;
        if (least && rent >= least) continue;
        least = rent;
        best = b;
    }
    return best;
}

Outcome Rivals::buy_restaurant(int32_t player) {
    constexpr int32_t kMostRestaurants = 19, kDays = 4, kReservePerSize = 20'000;
    constexpr float kRentAfterPurchase = 200;   // for each step of size
    Rival& r = rival(player);
    Company& c = *r.company();
    RivalPorts& ports = rival_ports();
    const int32_t count = c.restaurants().count, cash = r.cash();
    if (count > kMostRestaurants) return Outcome::Done;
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

    City& city = game().city();
    struct Offer { Building* building; int32_t guests, rent, price; };
    const auto look_for = [&](bool for_sale) {
        Offer o{};
        o.building = best_restaurant_site(player, city, for_sale, o.guests);
        if (o.building) { const RivalPorts::Quote q = ports.quote(city, *o.building, Work::Restaurant, r.company_number()); o.rent = q.rent; o.price = q.price; }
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
    const int32_t size = ports.is_empty_restaurant(*o.building) ? (o.building->sprite() - building_sprite::kEmptyRestaurant) >> 2 : 0;
    const int32_t id = open_restaurant(city.number(), *o.building, player, size, !buys);
    Restaurant& place = *c.restaurants().at<Restaurant>(id);
    place.bought() = buys;
    if (buys) {
        place.rent() = truncate(double(size + 1) * city.price_level() * kRentAfterPurchase);
        o.building->price() = o.price;
        ports.spend(place, RestaurantExpense::Building, float(o.price), false);
    } else {
        place.rent() = o.rent;
        ports.spend(place, RestaurantExpense::Rent, float(o.rent), false);
    }
    return Outcome::Done;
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
    const RivalPorts::Quote q = rival_ports().quote(*city, *b, Work::Restaurant, r.company_number());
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
    RivalPorts& ports = rival_ports();
    City& city = g.city(city_number);
    Rival& r = rival(player);
    const int32_t company = r.company_number();
    {
        const LockedGame lock;
        if (b.company() != kNobody && b.company() != company) return -1;    // somebody was faster
        take_off_market(b);
        ports.set_owner(city, b, company);
    }
    Company& c = *g.company(company);
    step_aside(true);
    auto* const place = static_cast<Restaurant*>(host().allocate(kBytes));
    ports.create(place, size, company, city_number);
    step_aside(false);
    int32_t id;
    {
        const LockedGame lock;
        ports.invent_name(*place);
        place->style() = 0;
        ports.move_into(*place, b);
        id = ports.add_restaurant(c, *place);
        place->number() = id;
        b.premises() = id;
        const int32_t sprite = b.sprite_from(building_sprite::of_size(building_sprite::kRestaurant, size));
        ports.start_work(city, b, finished ? Work::Change : Work::Restaurant, company, int32_t(BuildingType::Restaurant), sprite);
        if (finished) take_off_market(b);
        ports.check_all(*place);
    }
    if (r.is_computer()) enlarge_if_worthwhile(*place, nullptr);
    ports.map_changed(city);
    if (ports.city_map_is_open()) {
        ports.buildings_changed(true);
        if (company == g.own_player_company() && !g.shown_restaurant()) {
            g.shown_restaurant() = place;
            ports.choose_music();
        }
    }
    ports.buildings_changed(false);
    if (r.exists()) for (const Plan p : {Plan::CheckStores, Plan::ImproveStaff, Plan::Furnish, Plan::InventRecipe}) intend(player, p, id, -1);
    if (!r.is_computer() && c.restaurants().count == 2 && !c.warehouses().count) ports.hint_warehouse();
    return id;
}
int32_t Rivals::open_warehouse(int32_t city_number, Building& b, int32_t company, int32_t level, bool finished) {
    Game& g = game();
    RivalPorts& ports = rival_ports();
    City& city = g.city(city_number);
    Company& c = *g.company(company);
    Warehouse* w;
    int32_t id;
    {
        const LockedGame lock;
        const int32_t sprite = b.sprite_from(building_sprite::of_size(building_sprite::kWarehouse, level));
        ports.start_work(city, b, finished ? Work::Change : Work::Warehouse, company, int32_t(BuildingType::Warehouse), sprite);
        ports.map_changed(city);
        b.for_rent() = 0;
        w = ports.create_warehouse(host().allocate(Warehouse::kBytes));
        id = c.warehouses().add(w);
        b.premises() = id;
        ports.name_after_city(*w, city);
        w->company() = company;
        w->city() = city_number;
        w->level() = level;
        w->building() = &b;
        ++city.warehouses_built();
        ports.buildings_changed(false);
    }
    const RivalPorts::Quote q = ports.quote(city, b, Work::Warehouse, company);
    w->is_built() = !finished;
    if (finished) {
        w->rent() = q.rent;
        ports.pay_rent(*w);
    } else {
        w->rent() = 0;
        ports.pay(c, CompanyExpense::Building, float(q.price), false);
    }
    return id;
}

void Rivals::change(Restaurant& r, Restaurant::Change change) {
    constexpr int32_t kRestaurantsClosed = 7;   // a goal of a campaign
    if (change == Restaurant::Hold) rival_ports().set_campaign_progress(kRestaurantsClosed, 1);
    rival_ports().request_change(r, change);
}
// Closes a restaurant and remembers the place as a bad one. New ones get some time.
void Rivals::give_up(Restaurant& r, bool at_once) {
    constexpr int32_t kProbation = 2;
    Game& g = game();
    if (!at_once && g.quarter() - r.opened_on() < kProbation) return;
    int32_t (&places)[Rival::kRemembered] = rival_of(*g.company(r.company())).given_up()[r.city()];
    std::copy_backward(places, places + Rival::kRemembered - 1, places + Rival::kRemembered);
    places[0] = rival_ports().position_of(g.city(r.city()), *r.building());
    change(r, Restaurant::Hold);
    rival_ports().forget_reports(r);
}
void Rivals::close_down(Company& c) {
    constexpr int32_t kRivalsRuined = 0x13, kOnlyOne = 0x19;    // goals of a campaign
    Game& g = game();
    RivalPorts& ports = rival_ports();
    Rival& r = rival_of(c);
    const int32_t number = c.number();
    r.has_lost() = 1;
    const bool was_paused = is_paused(), own_thread = host().thread_id() == thread();
    if (!own_thread && !was_paused) stop_thinking();
    r.forget_intentions();
    const bool is_new = r.state() != Plan::CloseDown;
    r.state() = Plan::CloseDown;
    if (!own_thread && !was_paused) go_on_thinking();
    if (is_new) ports.company_lost(c, number == g.own_player_company());
    for (int32_t i = c.warehouses().count; i-- > 0;) if (Warehouse* const w = c.warehouses().at<Warehouse>(i)) ports.destroy_warehouse(*w);
    for (int32_t i = c.restaurants().count; i-- > 0;) if (Restaurant* const place = c.restaurants().at<Restaurant>(i)) give_up(*place, true);
    ports.go_bankrupt(c);
    c.cash() = 0;
    if (g.is_own(&c)) return;
    ports.count_for_campaign(kRivalsRuined);
    ports.count_for_campaign(kOnlyOne);
}

// Larger rooms when they would reach more guests, or when there are many and they bring money.
Outcome Rivals::enlarge_if_worthwhile(Restaurant& r, SlotReport* reports) {
    constexpr int32_t kLargest = 2, kReachAfter = 170, kDays = 2, kManyGuests = 9, kGoodProfit = 30'000;
    constexpr float kMuchMore = 1.4f;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    Company& c = *g.company(r.company());
    if (!rival_of(c).is_computer() || ports.level(c) < 1 || r.size() == kLargest || r.building()->hours_of_work() || r.pending_change()) return Outcome::Done;
    const int32_t radius = ports.radius(*r.building());
    City& city = g.city();
    const int32_t now = ports.guests_near(city, *r.building(), radius - 10), then = ports.guests_near(city, *r.building(), kReachAfter);
    const auto enlarge = [&] {
        ports.pay(c, CompanyExpense::Building, float(ports.extension_cost(city, Work::Restaurant, r.size())), false);
        change(r, Restaurant::Enlarge);
        return Outcome::Done;
    };
    if (then > truncate(double(now) * kMuchMore)) return enlarge();
    if (!reports) return Outcome::Done;
    int32_t no_seat = 0;
    for (int i = 0; i < kSlots; ++i) no_seat += reports[i].no_seat;
    int32_t sum, each[kDays];
    if (no_seat < kManyGuests || last_profits(r, sum, each, kDays) < kDays || sum < kGoodProfit) return Outcome::Done;
    return enlarge();
}
// More ovens when there are fewer than one for two cooks.
void Rivals::enlarge_if_crowded(Restaurant& r) {
    constexpr int kSlotsOfShift = 3;
    int32_t cooks[kSlots]{};
    for (int32_t i = 0, count = r.staff().count; i < count; ++i) {
        const Shift& s = *r.staff().at<Shift>(i);
        if (s.employee->profession() == Profession::Cook) for (int n = 0; n < kSlotsOfShift; ++n) ++cooks[(s.slot + n) & (kSlots - 1)];
    }
    if (rival_ports().count_ovens(r) < std::ranges::max(cooks) / 2) rival_ports().request_change(r, Restaurant::FurnishBySize);
}

Outcome Rivals::check_headquarters(int32_t player) {
    constexpr int32_t kMostLevel = 6;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    Rival& r = rival(player);
    const int32_t company = r.company_number(), cash = r.cash();
    Company& c = *g.company(company);
    Building* const headquarters = c.headquarters().get();
    if (headquarters && headquarters->hours_of_work()) return Outcome::Done;
    const int32_t count = g.company_count();
    if (count < 2) return Outcome::Done;
    int32_t highest = 0;                        // of the others
    for (int32_t i = 0; i < count; ++i) if (Company* const other = g.company(i); other != &c) highest = std::max(highest, ports.level(*other));
    const int32_t level = ports.level(c);
    City& city = g.city();
    if (level == ports.settings().most_headquarters) return Outcome::Done;
    if (headquarters && level) {
        if (level < 0 || level > kMostLevel) return Outcome::Done;
        const int32_t price = ports.extension_cost(city, Work::Headquarters, level);
        // Bold or angry players need less left over; everybody hurries who falls behind.
        int32_t wanted = truncate(((100 - std::max(r.boldness(), r.anger())) * 6 * 0.01 + 1) * price);
        if (level + 1 < highest) wanted = truncate(wanted * 0.5);
        if (wanted > cash) return Outcome::NoMoney;
        ports.pay(c, CompanyExpense::Headquarters, float(price), false);
        headquarters->price() = wanted;
        ports.start_work(city, *headquarters, Work::Headquarters, company, kAsItIs, kAsItIs);
        return Outcome::Done;
    }
    Building* const site = cheapest_site(c.number(), city, false);
    if (!site) return Outcome::TryAgain;
    const int32_t price = ports.quote(city, *site, Work::Headquarters, company).price;
    if ((highest > 1 ? truncate(price * 1.1) : price * 2) > cash) return Outcome::NoMoney;
    ports.pay(c, CompanyExpense::Headquarters, float(price), false);
    build_headquarters(company, city, *site, 0, false);
    site->price() = price;
    return Outcome::Done;
}
void Rivals::give_headquarters(Company& c, City& city, int32_t level) {
    if (rival_ports().level(c)) return;
    Building* const site = cheapest_site(c.number(), city, false);
    if (!site) return;
    build_headquarters(c.number(), city, *site, level, true);
    city.headquarters_level()[c.number()] = level;
}
void Rivals::build_headquarters(int32_t company, City& city, Building& site, int32_t level, bool finished) {
    const LockedGame lock;
    const int32_t sprite = site.sprite_from(building_sprite::of_size(building_sprite::kHeadquarters, level));
    rival_ports().start_work(city, site, finished ? Work::Change : Work::Headquarters, company, int32_t(BuildingType::Headquarters), sprite);
    rival_ports().map_changed(city);
    take_off_market(site);
    game().company(company)->headquarters() = &site;
}

Outcome Rivals::check_stores(int32_t player) {
    constexpr int32_t kUsualFreshness = 675, kSuppliers = 4;
    constexpr int32_t kWantedFreshness[] = {350, 580, 720, 1000};       // by style
    Game& g = game();
    RivalPorts& ports = rival_ports();
    Company& own = *rival(player).company();
    int32_t sum = 0;
    for (int32_t i = 0; i < own.restaurants().count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (!r) continue;
        supply(player, *r);
        if (uint32_t(r->style()) < std::size(kWantedFreshness)) sum += kWantedFreshness[r->style()];
    }
    const int32_t wanted = own.restaurants().count > 0 ? sum / own.restaurants().count : kUsualFreshness;
    Company& c = *g.company(rival(player).company_number());
    Warehouse* const w = c.warehouses().at<Warehouse>(0);
    if (!w) return Outcome::Done;
    City& city = g.city(w->city());
    int32_t best = 0, best_value = 0;
    for (int32_t i = 0; i < kSuppliers; ++i) {
        Supplier& s = ports.supplier(city, i);
        double value = 1000 / (ports.ingredient_price(c, city, s) + 1);
        if (s.freshness < wanted) value = value * s.freshness / wanted;
        if (const int32_t v = truncate(value); i == 0 || v > best_value) { best_value = v; best = i; }
    }
    ports.choose_supplier(*w, best);
    return Outcome::Done;
}
// One warehouse has to be enough. It grows with the number of restaurants.
Outcome Rivals::supply(int32_t player, Restaurant& r) {
    constexpr int32_t kRestaurantsPerLevel = 4, kMostLevel = 2;
    constexpr float kRentAfterPurchase = 200;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    const int32_t company = rival(player).company_number();
    Company& c = *g.company(company);
    if (c.warehouses().count > 0) {
        if (Warehouse* const w = c.warehouses().at<Warehouse>(0)) {
            Building& b = *w->building();
            if (w->level() < std::min(c.restaurants().count >> 2, kMostLevel) && !b.hours_of_work()) {
                static_assert(kRestaurantsPerLevel == 1 << 2);
                City& city = g.city(b.city());
                const int32_t price = ports.extension_cost(city, Work::Warehouse, w->level());
                if (ports.pay(c, CompanyExpense::Building, float(price), true)) {
                    b.price() = price;
                    ports.start_work(city, b, Work::Warehouse, company, kAsItIs, kAsItIs);
                }
            }
            if (ports.fill_level(*w) > 0) ports.supply_from(c, r, *w);
        }
    } else {
        const int32_t city_number = r.city();
        City& city = g.city(city_number);
        Building* b = cheapest_warehouse(company, city);
        const bool rents = b;
        if (!b) b = cheapest_site(company, city, true);
        if (!b) return Outcome::TryAgain;
        const RivalPorts::Quote q = ports.quote(city, *b, Work::Warehouse, company);
        Warehouse& w = *c.warehouses().at<Warehouse>(open_warehouse(city_number, *b, company, 0, rents));
        // Paid once more: open_warehouse() has already done it.
        w.is_built() = !rents;
        w.rent() = rents ? q.rent : truncate(double(city.price_level()) * kRentAfterPurchase);
        if (rents) ports.pay(c, CompanyExpense::WarehouseRent, float(q.rent), false);
        else ports.pay(c, CompanyExpense::Building, float(q.price), false);
    }
    r.warnings() |= Restaurant::StoreChecked;
    return Outcome::Done;
}

// Police stations keep criminals away. The more there are the more anger and money it takes.
Outcome Rivals::improve_security(int32_t player) {
    constexpr int32_t kMostStations = 5;
    RivalPorts& ports = rival_ports();
    City& city = game().city();
    const int32_t stations = ports.count(city, int32_t(BuildingType::Police));
    if (stations >= kMostStations) return Outcome::Done;
    Rival& r = rival(player);
    Company& c = *r.company();
    const double cash = c.cash();
    if (r.anger() <= r.boldness() * (stations + 1)) return Outcome::Done;
    Building* const site = best_police_site(player, city);
    if (!site) return Outcome::Done;
    const int32_t price = ports.quote(city, *site, Work::PoliceStation, r.company_number()).price;
    if ((stations * 3 + 1) * price <= truncate(cash)) return Outcome::Done;     // the original has this test the wrong way round
    if (!ports.pay(c, CompanyExpense::Building, float(price), true)) return Outcome::Done;
    site->price() = price;
    ports.start_work(city, *site, Work::PoliceStation, r.company_number(), kAsItIs, kAsItIs);
    return Outcome::Done;
}
void Rivals::place_police(int32_t count) {
    constexpr int32_t kMostStations = 5;
    Game& g = game();
    RivalPorts& ports = rival_ports();
    City& city = g.city();
    const int32_t companies = g.company_count();
    for (; count > 0 && ports.count(city, int32_t(BuildingType::Police)) < kMostStations; --count) {
        const int32_t company = int32_t(random().in_range(0, uint32_t(companies - 1)));     // whose prices count
        Building* const site = random_police_site(city);
        if (!site) return;
        site->price() = ports.quote(city, *site, Work::PoliceStation, company).price;
        ports.start_work(city, *site, Work::Change, company, int32_t(BuildingType::Police), site->sprite_from(building_sprite::kPolice));
        take_off_market(*site);
    }
}
} // namespace pc2::sim
