#include <cstring>
#include "sim/city.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"

namespace pc2::sim {
// The lists of buildings and applicants exist and are empty. The order is that of the file.
void City::load(Reader& in) {
    auto place_of_map = in.get<int32_t>();
    const List& maps = map_ports().library().maps();
    maps.to_position(place_of_map);
    map() = maps.at<Map>(place_of_map);
    in.get(number());
    in.get(file().name);
    in.get(file().short_name);
    in.read(headquarters_level(), kCompanies * 4);
    const auto bytes = in.get<uint32_t>();
    if (bytes != sizeof(CityFile)) file() = {}; // an older version, with less
    in.read(&file(), bytes);
    in.read(mayor_donations(), kCompanies * 4);
    in.get(warehouses_built());
    in.read(suppliers(), kSuppliers * sizeof(Supplier));
    in.get(official_consent());
    in.read(police_attention(), kCompanies * 4);
    in.read(mayor_favour(), kCompanies * 4);
    in.read(official_favour(), kCompanies * 4);
    in.read(violations(), kViolations * sizeof(Violations));
    in.read(inspections_by_place(), kOffices * sizeof(Inspections));
    in.get(events());
    in.read(police_donations(), kCompanies * 4);
    in.get(favourites());
    for (int32_t* const f : {&people_killed(), &gangsters_jailed(), &employees_killed(), &fire_bombs(), &police_stations()}) in.get(*f);
    in.read(squads(), kSquads * sizeof(PoliceSquad));
    for (int32_t* const f : {&hours_to_event(), &event(), &hours_to_change(), &hours_to_fashion(), &contest_group(), &contest_hours(), &contest_prize(),
                             &contest_duration()}) in.get(*f);
    for (int32_t left = in.get<int32_t>(); left > 0; --left) {
        auto& b = *static_cast<Building*>(host().allocate(Building::kBytes));
        b.load(in);
        buildings().add(&b);
    }
    const auto looking = in.get<int32_t>();
    if (looking < 0 || looking > kMostSavedEntries) return in.fail();
    for (int32_t i = 0; i < looking; ++i) {
        const auto place = in.get<int32_t>(), file = in.get<int32_t>();
        auto* const a = static_cast<Applicant*>(host().allocate(sizeof(Applicant)));
        *a = {game().staff().at<Employee>(file), place};
        applicants().add(a);
    }
    in.get(unused_10a4());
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
