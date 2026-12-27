// Saving and closing a town, and the settings that its file proposes.
#include "sim/city.h"
#include "sim/rivals.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/settings.h"
#include "sim/stream.h"

namespace pc2::sim {
void City::propose_settings() {
    GameSettings& s = city_work_ports().settings();
    s.difficulty = file().difficulty;
    s.population = file().population;
    s.play_time = file().play_time;
    s.start_headquarters = file().start_headquarters;
    s.has_start_headquarters = 1;
    s.most_headquarters = file().most_headquarters;
    s.has_most_headquarters = 1;
    for (int i = 0; i < 3; ++i) s.goals[i] = file().goals[i];
}
void City::start_rival(Company& c) {
    const GameSettings& s = city_work_ports().settings();
    const int32_t number = c.player();
    if (s.start_headquarters > 0 && s.has_start_headquarters) game().rivals()->give_headquarters(c, *this, s.start_headquarters);
    if (s.free_game) {
        if (s.rivals_have_restaurants) game().rivals()->give_first_restaurant(number, 0, false, -1);
        return;
    }
    for (int32_t i = 0; i < file().branch_count; ++i)
        if (const CityFile::Branch& b = file().branches[i]; b.company == number)
            game().rivals()->give_first_restaurant(number, b.size, b.is_built != 0, b.interior);
}

void City::save(Writer& to) {
    to.put(map()->library()->maps().id_of(map().value));
    to.put(number());
    to.write(file().name, sizeof file().name);
    to.write(file().short_name, sizeof file().short_name);
    to.write(headquarters_level(), kCompanies * 4);
    to.put(uint32_t(sizeof(CityFile)));
    to.put(file());
    to.write(mayor_donations(), kCompanies * 4);
    to.put(warehouses_built());
    to.write(suppliers(), kSuppliers * sizeof(Supplier));
    to.put(official_consent());
    to.write(police_attention(), kCompanies * 4);
    to.write(mayor_favour(), kCompanies * 4);
    to.write(official_favour(), kCompanies * 4);
    to.write(violations(), kViolations * sizeof(Violations));
    to.write(inspections_by_place(), kOffices * sizeof(Inspections));
    to.put(events());
    to.write(police_donations(), kCompanies * 4);
    to.put(favourites());
    to.put(people_killed());
    to.put(gangsters_jailed());
    to.put(employees_killed());
    to.put(fire_bombs());
    to.put(police_stations());
    to.write(squads(), kSquads * sizeof(PoliceSquad));
    to.put(hours_to_event());
    to.put(event());
    to.put(hours_to_change());
    to.put(hours_to_fashion());
    to.put(contest_group());
    to.put(contest_hours());
    to.put(contest_prize());
    to.put(contest_duration());
    to.put(buildings().count);
    for (Building* b : items<Building>(buildings())) b->save(to);
    to.put(applicants().count);
    for (Applicant* a : items<Applicant>(applicants())) {
        to.put(a->place);
        to.put(game().staff().id_of(a->employee.value));
    }
    to.put(unused_10a4());
}
void City::destroy() {
    if (map()) host().destroy(map().get());
    for (Building* b : items<Building>(buildings())) if (b) host().destroy(b);
    buildings().clear();
    for (Applicant* a : items<Applicant>(applicants())) host().release(a);
    applicants().clear();
    if (small_picture()) host().destroy(small_picture().get());
    applicants().destroy();
    buildings().destroy();
}
} // namespace pc2::sim
