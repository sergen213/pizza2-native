// What a town begins with: houses, inhabitants and the first dates.
#include <algorithm>
#include <cstring>
#include <string>
#include "sim/building_entrances.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/city_titles.h"
#include "sim/drawing_ports.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/ingredient.h"
#include "sim/lock.h"
#include "sim/map_ports.h"
#include "sim/names.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/sprite.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNone = -1, kSpace = 16;       // the second one is a phrase
constexpr int32_t kStanding = 12;               // first of the pictures of somebody who does not walk
int32_t draw(int32_t low, int32_t high) { return int32_t(random().in_range(low, uint32_t(high))); }
void arrive(Person& p, const char* name) {
    std::strcpy(p.name(), name);
    add_person(game(), p);
}
Map* load_map(const char* file) {
    SpriteLibrary& library = map_ports().library();
    Map& m = *static_cast<Map*>(host().allocate(Map::kBytes));
    m.vtable() = host().vtable(Class::Map);
    m.create(library, file);
    library.maps().add(&m);
    return &m;
}
} // namespace

void City::create(Reader& saved) {
    buildings().create(0);
    applicants().create(0);
    vtable() = host().vtable(Class::City);
    load(saved);
    load_small_picture();                       // a second time, as the original does
}
void City::create(char* file_name) {
    buildings().create(0);
    applicants().create(0);
    vtable() = host().vtable(Class::City);
    for (size_t n = std::strlen(file_name); n && file_name[n - 1] <= ' ';) file_name[--n] = 0;
    CityFile* const read = load_city_file(*program().files, (std::string(file_name) + ".ini").c_str());
    if (read) file() = *read;
    host().release(read);
    people_killed() = gangsters_jailed() = employees_killed() = fire_bombs() = police_stations() = 0;
    hours_to_fashion() = draw(kLeastHoursToFashion, kMostHoursToFashion);
    hours_to_change() = draw(kLeastHoursToChange, kMostHoursToChange);
    contest_group() = contest_hours() = contest_prize() = contest_duration() = 0;
    event() = kNone;
    plan_event();
    warehouses_built() = unused_10a4() = 0;
    for (int c = 0; c < kCompanies; ++c) {
        std::ranges::fill(official_consent()[c], 100);
        police_attention()[c] = official_favour()[c] = 100;
        mayor_favour()[c] = kUsualMayorFavour;
        police_donations()[c] = headquarters_level()[c] = 0;
        mayor_donations()[c] = 0;
        for (auto& event : events()) event[c] = 0;
    }
    std::fill_n(violations(), kViolations, Violations{});
    for (int o = 0; o < kOffices; ++o) inspections(Office(o)) = {};
    for (int i = 0; i < kSquads; ++i) {
        PoliceSquad& s = squads()[i];
        s.state = s.restaurant = s.officers = kNone;
        s.killed = s.returned = 0;
        s.unused_14 = s.has_station = 0;
    }
    for (int g = 0; g < kGuestGroups; ++g) for (int i = 0; i < kFavourites; ++i) favourites()[g][i] = draw(0, kIngredients - 1);
    map() = load_map((std::string(file_name) + ".iso").c_str());
    host().destroy(program().names.get());
    program().names = load_names(*program().files, ("names_" + std::string(short_name()) + ".txt").c_str());
    load_small_picture();
}

void City::load_small_picture() {
    small_picture() = new_sprite(drawing_ports().display_surface(), *program().files, ("Maps\\" + std::string(short_name()) + ".spr").c_str());
}
void City::create_buildings() {
    if (!map()) return;
    Map& m = *map();
    Point start{0, 0};                          // the view begins at the special building
    for (int32_t number = 0; number < m.cell_count(); ++number) {
        Cell& c = *m.cell(number);
        if (!c.state) continue;
        const int32_t sprite = c.state->object.sprite;
        const BuildingType type = sprite < 0 ? BuildingType::Any : type_by_sprite(sprite);
        if (type == BuildingType::Any) continue;
        Building& b = *static_cast<Building*>(host().allocate(Building::kBytes));
        b.create();
        b.type() = type;
        b.set_sprite(sprite);
        b.set_area(m, c);
        b.place() = uint16_t(c.state->number);
        b.city() = this->number();
        b.set_price();
        if (type == BuildingType::SpecialBuilding) start = m.middle(c);
        if (b.facing() != kNone) {
            const bool on_its_place = type == BuildingType::UndergroundStation || type == BuildingType::Playground || type == BuildingType::Pavilion;
            const Point before = m.middle(on_its_place ? c : *m.neighbour(&c, Side(b.facing())));
            b.set_door(*m.connect_door(before.x - m.view_x(), before.y - m.view_y(), b.facing()));
            constexpr int32_t kMostDoors = 10, kFarthest = 250;
            m.nodes_near(b.more_doors(), *m.node(Graph::Footpaths, b.door()), kMostDoors, kFarthest);
        }
        if (type == BuildingType::Poster) b.create_influence(3);
        buildings().add(&b);
    }
    const Point corner = m.corner_of_view(start);
    m.move_view(corner.x, corner.y);
}

void City::populate(int32_t count, int32_t gangsters) {
    constexpr int32_t kMostCars = 100, kApplicants = 10, kPunks = 10;
    const NameTable& names = *program().names;
    const auto somebody = [&](Role role) -> Person& { return new_person(role, number()); };
    const auto titled = [&](Role role, CityText title, int32_t many) {
        for (; many > 0; --many) {
            Person& p = somebody(role);
            names.with_first_name(p.look(), p.name(), text(title));
            add_person(game(), p);
        }
    };
    const auto with_full_name = [&](Person& p, int32_t look) {
        names.full_name(look, p.name(), texts()[kSpace]);
        add_person(game(), p);
    };
    population() = count;
    for (int32_t group = 0; group < kGuestGroups; ++group)
        for (int32_t left = truncate(double(share()[group] * count) * 0.01f + 0.5); left > 0; --left) {
            Person& p = new_person(Role(group), number(), random().next() & 1);
            with_full_name(p, p.look());
        }
    for (int32_t left = std::min(count >> 1, kMostCars); left > 0; --left) {
        Car& c = *static_cast<Car*>(host().allocate(Car::kBytes));
        c.create(*this);
        game().cars().add(&c);
        c.put_somewhere();
    }
    for (int job = 0; job < int(Profession::Count); ++job) for (int i = 0; i < kApplicants; ++i) add_new_applicant(Profession(job));
    arrive(somebody(Role::Mayor), text(CityText::Mayor));
    constexpr CityText kOffices[] = {CityText::HealthOffice, CityText::EmploymentOffice, CityText::TaxOffice};
    for (int32_t office = 0; office < 3; ++office) {
        Person& p = somebody(Role::Official);
        arrive(p, text(kOffices[office]));
        p.partner() = office;
    }
    titled(Role::Punk, CityText::Punk, kPunks);
    titled(Role::Gangster, CityText::Gangster, gangsters);
    titled(Role::Thug, CityText::Thug, gangsters * 2);
    titled(Role::Courier, CityText::Courier, gangsters * 3);
    for (int32_t left = gangsters * 4; left > 0; --left) with_full_name(somebody(Role::Guard), 0);
    arrive(somebody(Role::FatMan), text(CityText::FatMan));
    for (const Role role : {Role::Celebrity, Role::CelebrityGuest}) {
        Person& p = somebody(role);
        names.with_family_name(p.name(), text(CityText::Celebrity));
        add_person(game(), p);
    }
    for (int32_t i = 0; i < buildings().count; ++i) buildings().at<Building>(i)->update_lights(*map());
}

// ---- for a purpose -------------------------------------------------------------------------------------------------------
Person* City::send_to(Restaurant& r, Role role) {
    Person& p = new_person(role, number(), 0, &r);
    arrive(p, role_name(role));
    r.building()->enter(p);
    return &p;
}
Person* City::start_explosion(int32_t kind, Building& b) {
    Person& p = new_person(Role::Explosion, number());
    arrive(p, "Bang!!");
    Map& shown = *game().city(game().current_city())->map();
    const Point at = b.middle(shown);
    p.place_at(at);
    p.set_state(State::Arrived);
    p.home() = &b;
    p.counter() = 6;
    p.target() = kind;
    return &p;
}
bool City::send_exterminator(int32_t kind, Restaurant& r) {
    constexpr int32_t kCheap = 1, kThoroughPrice = 10'000, kCheapPrice = 1'000;
    Person& p = new_person(Role::Exterminator, number());
    arrive(p, text(CityText::Exterminator));
    p.go_to(*r.building(), Errand::Visit);
    p.set_job(Job(kind));
    if (kind != kCheap) return r.spend(int(Expense::Repairs), kThoroughPrice, true, kAll);
    r.spend(int(Expense::Repairs), kCheapPrice, false, kAll);
    return true;
}
void City::send_cleaner(Restaurant& r) {
    const Locked map(game().figures_lock()), people(game().drawing_lock());
    Person& p = new_person(Role::Cleaner, number(), 0, &r);
    arrive(p, (std::string(text(CityText::Cleaner)) + ' ' + r.name()).c_str());
    r.building()->enter(p);
    p.place_at(r.map()->random_entrance());
    p.set_state(State::Deciding);
    p.start_motion(kStanding);
    p.stop_motion();
}
void City::send_flyer_boy(Restaurant& r) {
    Person& p = new_person(Role::FlyerBoy, number());
    arrive(p, text(CityText::FlyerBoy));
    p.appear_at(*r.building(), false);
    p.home() = r.building();
    p.set_state(State::GoingToWork);
    p.walk_about();
}
void City::call_flyer_boy_home(Restaurant& r) {
    const Locked figures(game().figures_lock());
    List& people = game().people();
    for (int32_t i = 0; i < people.count; ++i) {
        Person& p = *people.at<Person>(i);
        if (p.role() != Role::FlyerBoy || p.condition() == Condition::Dismissed || p.home() != r.building()) continue;
        if (!p.is_walking()) p.stop_motion();
        p.go_to(p.need_home(), Errand::GoHome);
        p.set_state(State::AtBuilding);
        p.condition() = Condition::Dismissed;
        return;
    }
}
} // namespace pc2::sim
