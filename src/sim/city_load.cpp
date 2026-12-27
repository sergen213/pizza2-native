#include <cstring>
#include "sim/city.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"

namespace pc2::sim {
// The lists of buildings and applicants exist and are empty. The order is that of the file.
void City::load(Reader& r) {
    auto place_of_map = r.get<int32_t>();
    const List& maps = map_ports().library().maps();
    maps.to_position(place_of_map);
    map() = maps.at<Map>(place_of_map);
    r.get(number());
    r.get(file().name);
    r.get(file().short_name);
    r.read(headquarters_level(), kCompanies * 4);
    const auto bytes = r.get<uint32_t>();
    if (bytes != sizeof(CityFile)) file() = {}; // an older version, with less
    r.read(&file(), bytes);
    r.read(mayor_donations(), kCompanies * 4);
    r.get(warehouses_built());
    r.read(suppliers(), kSuppliers * sizeof(Supplier));
    r.get(official_consent());
    r.read(police_attention(), kCompanies * 4);
    r.read(mayor_favour(), kCompanies * 4);
    r.read(official_favour(), kCompanies * 4);
    r.read(violations(), kViolations * sizeof(Violations));
    r.read(inspections_by_place(), kOffices * sizeof(Inspections));
    r.get(events());
    r.read(police_donations(), kCompanies * 4);
    r.get(favourites());
    for (int32_t* const f : {&people_killed(), &gangsters_jailed(), &employees_killed(), &fire_bombs(), &police_stations()}) r.get(*f);
    r.read(squads(), kSquads * sizeof(PoliceSquad));
    for (int32_t* const f : {&hours_to_event(), &event(), &hours_to_change(), &hours_to_fashion(), &contest_group(), &contest_hours(), &contest_prize(),
                             &contest_duration()}) r.get(*f);
    for (int32_t left = r.get<int32_t>(); left > 0; --left) {
        auto& b = *static_cast<Building*>(host().allocate(Building::kBytes));
        b.load(r);
        buildings().add(&b);
    }
    const auto looking = r.get<int32_t>();
    if (looking < 0 || looking > kMostSavedEntries) return r.fail();
    for (int32_t i = 0; i < looking; ++i) {
        const auto place = r.get<int32_t>(), file = r.get<int32_t>();
        auto* const a = static_cast<Applicant*>(host().allocate(sizeof(Applicant)));
        *a = {game().staff().at<Employee>(file), place};
        applicants().add(a);
    }
    r.get(unused_10a4());
    find_stations();
    load_small_picture();
}
void City::find_stations() {
    const WorkList stations(buildings_of(BuildingType::UndergroundStation, nullptr, false));
    for (int32_t i = 0; i < stations->count; ++i)
        if (Node* const n = map()->node(Graph::Footpaths, stations->at<Building>(i)->door()); n && n->kind == Node::kStation) map()->stations().add(n);
    stations->clear();
}
} // namespace pc2::sim
