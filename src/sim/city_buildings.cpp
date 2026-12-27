// The houses of a town: finding them, changing them, new ones and those that fall into ruin.
#include <algorithm>
#include <cstring>
#include <limits>
#include <vector>
#include "sim/ad_campaign.h"
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_view.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/restaurant.h"

namespace pc2::sim {
namespace {
CityWorkPorts* g_ports = nullptr;

int32_t square(int32_t v) { return v * v; }
// Rows count twice: the city is seen from an angle.
int32_t distance_squared(int32_t dx, int32_t dy) { return square(dx) + square(dy) * 4; }
int32_t limit_squared(int32_t radius) { return square(radius) * 4; }
int32_t distance_squared(Point a, Point b) { return distance_squared(a.x - b.x, a.y - b.y); }
Point middle_of(Building& b) { return {b.x(), b.y()}; }

bool is_empty_restaurant(BuildingType t) { return t >= BuildingType::EmptyRestaurant && t <= BuildingType::EmptyRestaurant3; }

struct Needed { BuildingType type; int32_t count; };
template <size_t N> BuildingType missing(City& city, Needed (&needed)[N], int32_t swaps, uint32_t last_swapped) {
    for (; swaps > 0; --swaps) {
        Needed& a = needed[random().in_range(0, last_swapped)];
        std::swap(a, needed[random().in_range(0, last_swapped)]);
    }
    for (const Needed& n : needed) if (city.count(n.type) < n.count) return n.type;
    return needed[random().in_range(0, N - 1)].type;
}
} // namespace

void set_city_work_ports(CityWorkPorts& p) { g_ports = &p; }
CityWorkPorts& city_work_ports() { return *g_ports; }

Building* City::random_building(BuildingType type, Building* except, bool for_sale) {
    if (type == BuildingType::OtherResidence) type = BuildingType::Residence;
    std::vector<Building*> found;
    for (Building* b : items<Building>(buildings()))
        if (b->type() == type && b->facing() != -1 && (!for_sale || b->can_be_bought()) && b != except) found.push_back(b);
    return found.empty() ? nullptr : found[random().in_range(0, uint32_t(found.size() - 1))];
}
int32_t City::id_of(Building* b) { return buildings().id_of(address_of(b)); }
Building* City::building(int32_t position_or_id) {
    buildings().to_position(position_or_id);
    return buildings().at<Building>(position_or_id);
}
Building* City::building_at(int32_t place) {
    for (Building* b : items<Building>(buildings())) if (b->place() == place) return b;
    return nullptr;
}
int32_t City::position_of(Building* b) { return buildings().position_of(address_of(b)); }
int32_t City::count(BuildingType type) {
    int32_t n = 0;
    for (Building* b : items<Building>(buildings())) {
        if (b->facing() == -1) continue;
        n += b->hours_of_work() > 0 && b->next_type() == type;
        n += b->type() == type;
    }
    return n;
}

Building* City::nearest_department_store(Building& from) {
    Node* const start = map()->node(Graph::Footpaths, from.door());
    Building* nearest = nullptr;
    constexpr int32_t kFartherThanAny = 10'000'000;
    int32_t least = kFartherThanAny;
    for (Building* b : items<Building>(buildings())) {
        if (b->type() != BuildingType::DepartmentStore || b->door() == -1) continue;
        const int32_t distance = map()->distance(*start, *map()->node(Graph::Footpaths, b->door()), nullptr);
        if (distance < least) { least = distance; nearest = b; }
    }
    return nearest;
}
List* City::buildings_near(Map&, BuildingType type, Node& centre, int32_t radius, int32_t for_sale) {
    List* const found = new_list();
    for (Building* b : items<Building>(buildings())) {
        if (b->facing() == -1 || (for_sale && (!b->can_be_bought() || b->hours_of_work() > 0))) continue;
        if (b->type() != type && type != BuildingType::Any) continue;
        // Without advertising the radius is -1, which reaches exactly as far as 1.
        if (distance_squared(middle_of(*b), {centre.x, centre.y}) < limit_squared(radius ? radius : b->advertising_radius())) found->add(b);
    }
    return found;
}
List* City::advertised_restaurants(int32_t group, int32_t x, int32_t y) {
    List* const found = new_list();
    for (Building* b : items<Building>(buildings())) {
        if ((b->type() != BuildingType::Restaurant && b->type() != BuildingType::Poster) || !b->influence()) continue;
        const int32_t radius = b->influence()->radius();
        if (radius == -1 || distance_squared(map()->middle(*map()->cell(b->place())), {x, y}) >= limit_squared(radius)) continue;
        if (b->type() == BuildingType::Poster) {
            Company& c = *game().company_or_none(b->company());
            AdCampaign* poster = nullptr;
            for (AdCampaign* a : items<AdCampaign>(c.campaigns()))
                if (a->kind() == AdCampaign::Kind::Poster && a->place() == b->place()) { poster = a; break; }
            constexpr int32_t kUsualRating = 50;
            if (!poster->running() || poster->rating_for(c.number(), group) <= kUsualRating) continue;
            b = c.restaurants().at<Restaurant>(poster->restaurant())->building().get();
        }
        if (found->id_of(address_of(b)) == -1) found->add(b);
    }
    return found;
}
int32_t City::guests_near(Building& centre, int32_t radius) {
    const Point middle = map()->middle(*map()->cell(centre.place()));
    for (Building* b : items<Building>(buildings())) if (b->facing() != -1) b->counter() = 0;
    for (Person* p : items<Person>(game().people())) if (p->has_plan()) for (int i = 0; i < Person::kTimeZones; ++i) ++p->plan(i)->counter();
    int32_t guests = 0;
    for (Building* b : items<Building>(buildings())) {
        if (b->facing() == -1) continue;
        const Node& door = *map()->node(Graph::Footpaths, b->door());
        if (distance_squared({door.x, door.y}, middle) >= limit_squared(radius)) continue;
        guests += b->type() == BuildingType::UndergroundStation ? file().population >> 3 : b->counter();
    }
    return guests;
}
int32_t City::guests_by_day(Building& centre, int32_t (&counts)[kGuestGroups][Person::kTimeZones]) {
    constexpr int32_t kRadius = 200;
    std::memset(counts, 0, sizeof counts);
    const Point middle = middle_of(centre);
    std::vector<Building*> near;
    for (Building* b : items<Building>(buildings())) if (distance_squared(middle, middle_of(*b)) < limit_squared(kRadius)) near.push_back(b);
    std::ranges::sort(near);
    int32_t all = 0;
    for (Person* p : items<Person>(game().people())) {
        if (p->city() != number() || !p->is_guest()) continue;
        for (int i = 0; i < Person::kTimeZones; ++i) {
            if (!std::ranges::binary_search(near, p->plan(i).get())) continue;
            ++counts[p->guest_group()][i];
            ++all;
        }
    }
    return all;
}

void City::set_owner(Building& b, int32_t company) {
    b.set_owner(*map(), company);
    map()->changed() = 1;
    if (company == kNobody) b.hours_of_work() = 0;
}
void City::add_station(Building& b) {
    b.station() = police_stations();
    station_built(police_stations());
    open_stations(&b);
    ++police_stations();
}
int32_t City::start_work(Building& building, Work work, int32_t company, BuildingType type, int32_t sprite) {
    using namespace building_sprite;
    Map& its_map = *game().cities().at<City>(building.city())->map();
    BuildingType now = BuildingType::BuildingSite;
    int32_t taken_size = 0;
    const auto build = [&building](BuildingType what, int32_t looks, int32_t hours) {
        building.hours_of_work() = hours;
        building.for_sale() = building.for_rent() = 0;
        building.next_type() = what;
        building.next_sprite() = looks;
    };
    switch (work) {
    case Work::Restaurant:
    case Work::Warehouse: {
        const bool restaurant = work == Work::Restaurant;
        const BuildingType wanted = restaurant ? BuildingType::Restaurant : BuildingType::Warehouse;
        const int32_t site = restaurant ? kRestaurantSite : kWarehouseSite, finished = restaurant ? kRestaurant : kWarehouse, hours = restaurant ? 2 : 3;
        if (building.type() == wanted) { // an extension; business goes on
            now = wanted;
            const int32_t larger = building.size_by_sprite() + 1;
            building.hours_of_work() = hours;
            building.next_type() = wanted;
            building.next_sprite() = building.sprite_from(of_size(finished, larger));
            sprite = building.sprite_from(of_size(site, larger));
        } else if (is_empty_restaurant(building.type())) { // also for a warehouse; empty warehouses have other types and end up below
            now = wanted;
            taken_size = int32_t(building.type()) - int32_t(BuildingType::EmptyRestaurant);
            sprite = building.sprite_from(of_size(site, taken_size));
        } else {
            const int32_t looks = sprite == -1 ? building.sprite_from(finished) : sprite;
            sprite = building.sprite_from(site);
            building.evict();
            build(wanted, looks, hours);
        }
        break;
    }
    case Work::PoliceStation:
        sprite = building.sprite_from(kPoliceSite);
        building.evict();
        build(BuildingType::Police, building.sprite_from(kPolice), 5);
        break;
    case Work::Headquarters: {
        const int32_t level = headquarters_level()[company];
        sprite = building.sprite_from(of_size(kHeadquartersSite, level));
        const int32_t looks = building.sprite_from(of_size(kHeadquarters, level));
        if (!level) building.evict();
        build(BuildingType::Headquarters, looks, 4);
        break;
    }
    case Work::OtherBuilding:
        building.evict();
        building.hours_of_work() = int32_t(random().in_range(6, 10));
        building.next_type() = type;
        building.next_sprite() = sprite;
        sprite = building.sprite_from(kSite);
        break;
    case Work::Change:
        now = type;
        if (!building.looks_like_empty_restaurant()) building.evict();
        if (type == BuildingType::Police) add_station(building);
        break;
    case Work::Demolition:
        now = type;
        sprite = building.sprite_from(kRuin);
        building.evict();
        break;
    }
    if (now == BuildingType::BuildingSite) building.set_owner(its_map, company);
    else set_owner(building, company);
    building.change_to(now, sprite);
    draw_small_map(game());
    its_map.changed() = 1;
    return taken_size;
}
void City::build_like(Building& b, BuildingType type, Building& model) {
    start_work(b, Work::OtherBuilding, kNobody, type, b.sprite_from(model.sprite() - model.direction_in_sprites()));
}
void City::rebuild_as(Building& b, BuildingType type) {
    if (Building* const model = random_building(type, &b, true)) build_like(b, type, *model);
}

BuildingType City::missing_type(bool for_whole_city) {
    using enum BuildingType;
    // The first ones change places with each other; what comes last is only built when nothing else is missing.
    if (for_whole_city) {
        Needed needed[] = {{Pub, 5}, {DepartmentStore, 6}, {Office, 4}, {Factory, 4}, {School, 3}, {University, 4}, {Bank, 4}, {Hotel, 4},
                           {Cinema, 3}, {Residence, 20}, {Opera, 1}};
        return missing(*this, needed, int32_t(random().in_range(4, 7)), 8);
    }
    Needed needed[] = {{Opera, 1}, {Cinema, 3}, {Pub, 5}, {School, 3}, {Office, 4}, {Factory, 4}};
    return missing(*this, needed, int32_t(random().in_range(3, 6)), 3);
}

void City::develop(int32_t company, bool better) {
    if (company == kNobody) {
        const WorkList candidates(buildings_of(BuildingType::Any, nullptr, true));
        for (;;) {
            Building* const b = candidates->at<Building>(int32_t(random().in_range(0, uint32_t(candidates->count - 1))));
            const BuildingType type = missing_type(true);
            if (Building* const model = random_building(type, b, false)) return build_like(*b, type, *model);
        }
    }
    Company& c = *game().company_or_none(company);
    if (!c.restaurants().count) return;
    Restaurant* const r = c.restaurants().at<Restaurant>(int32_t(random().in_range(0, uint32_t(c.restaurants().count - 1))));
    constexpr int32_t kRadius = 180;
    const WorkList near(buildings_near(*map(), BuildingType::Any, *map()->node(Graph::Footpaths, r->building()->door()), kRadius, true));
    const uint32_t count = uint32_t(near->count);
    if (!count) return;
    int32_t* const visits = static_cast<int32_t*>(host().allocate(count * 4));
    int32_t* const order = static_cast<int32_t*>(host().allocate(count * 4));
    std::fill_n(visits, count, 0);
    for (uint32_t i = 0; i < count; ++i) order[i] = int32_t(i);
    for (Person* p : items<Person>(game().people()))
        if (p->is_guest()) for (uint32_t i = 0; i < count; ++i)
            visits[i] += int32_t(std::count(&p->plan(0), &p->plan(0) + Person::kTimeZones, Ptr(near->at<Building>(int32_t(i)))));
    original_sort(std::span(order, count), [&](int32_t a, int32_t b) { return visits[a] == visits[b] ? 0 : visits[a] < visits[b] ? -1 : 1; });
    // In both cases the building that the fewest guests visit has to go; a residence attracts nobody.
    Building& b = *near->at<Building>(order[0]);
    const BuildingType type = better ? missing_type(false) : BuildingType::Residence;
    // The original crashes when the city has no building of this type to copy.
    if (Building* const model = random_building(type, nullptr, false)) {
        build_like(b, type, *model);
        ++events()[int(CityEvent::BuildingsArranged)][company];
    }
    host().release(order);
    host().release(visits);
}
void City::move_guests() {
    constexpr int32_t kPercentWhoStay = 80, kPercentAtFactories = 50;
    const WorkList guests(list_free_guests(game()));
    for (Person* p : items<Person>(*guests)) {
        if (random().in_range(1, 100) <= kPercentWhoStay) continue;
        for (int i = 0; i < Person::kTimeZones - 1; ++i) { // the last one stays, as homes do
            Building& old = *p->plan(i);
            if (old.type() == BuildingType::Residence) continue;
            const BuildingType type = old.type() == BuildingType::Factory && random().in_range(1, 100) > kPercentAtFactories ? BuildingType::Dock : old.type();
            const WorkList others(buildings_of(type, &old, false));
            if (others->count <= 0) continue;
            if (Building* const b = others->at<Building>(int32_t(random().in_range(0, uint32_t(others->count - 1))))) p->plan(i) = b;
        }
    }
}

// Signs are animations of the building's picture, with one sequence for every colour and logo.
void City::change_signs(bool on, Building& b, const char* colour_name, int32_t colour, const char* logo_name, int32_t logo) {
    constexpr uint8_t kStartedByRules = 2;
    Layer& picture = map()->cell(b.place())->state->object;
    for (int32_t i = 0; i < picture.animation_count; ++i) {
        CellAnimation& a = picture.animations[i];
        if (a.kind->runs_always != kStartedByRules) continue;
        const auto change = [&](const char* name, int32_t sequence) {
            if (!std::strstr(a.kind->name, name)) return;
            a.runs = on;
            if (on) a.kind->set->start(a.animation, sequence);
            else a.kind->set->stop(a.animation);
        };
        change(colour_name, colour);
        change(logo_name, logo);
    }
}
void City::show_signs(bool on, Building& b, Company& c) {
    const Locked lock(game().map_lock());
    change_signs(on, b, "SCHILD", c.colour_index() + 1, "ZLOGO", c.logo() + 1);
}
void City::show_poster(bool on, Building& b, Company& c) {
    const Locked lock(game().map_lock());
    change_signs(on, b, "FARBANIM", c.colour_index(), "LOGO", c.logo());
}

static Restaurant* best_of_all(auto rate) {
    constexpr int32_t kLeast = 30;
    Restaurant* best = nullptr;
    int32_t highest = -1;
    for (int i = 0; i < kCompanies; ++i) {
        Company* const c = game().company_or_none(i);
        if (!c) continue;
        for (Restaurant* r : items<Restaurant>(c->restaurants()))
            if (const int32_t rating = r ? rate(*r) : -1; rating > highest) { highest = rating; best = r; }
    }
    return highest < kLeast ? nullptr : best;
}
Restaurant* best_restaurant(int32_t group) {
    return best_of_all([group](Restaurant& r) {
        if (group != -1) return r.rating(group, true);
        int32_t sum = 0;
        for (int i = 0; i < kGuestGroups; ++i) sum += r.rating(i, true);
        return sum / kGuestGroups;
    });
}
Restaurant* best_room() { return best_of_all([](Restaurant& r) { return r.room_rating(kAll); }); }
Building* favourite_of(Person& p, List& restaurants) {
    // Of several equal ones the last. An empty list comes back itself; callers do not ask with one.
    Building* favourite = reinterpret_cast<Building*>(&restaurants);
    constexpr int32_t kWorseThanAny = -10'000;
    int32_t highest = kWorseThanAny;
    for (Building* b : items<Building>(restaurants)) {
        const int32_t opinion = p.opinion(game().restaurant(b->company(), b->premises())->company());
        if (opinion >= highest) { highest = opinion; favourite = b; }
    }
    return favourite;
}
} // namespace pc2::sim
