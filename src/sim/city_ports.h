#pragma once
#include "sim/city.h"

namespace pc2::sim {
enum class CityText { Mayor, HealthOffice, EmploymentOffice, TaxOffice, Punk, Gangster, Thug, Courier, FatMan, Celebrity, Exterminator, FlyerBoy, Cleaner };

class CityPorts {
public:
    virtual Map* map(int32_t number) = 0;
    virtual int32_t count_buildings(City&, BuildingType) = 0;
    virtual int32_t visits_planned(Building&) = 0;                          // by guests, on all time zones of a day
    virtual int32_t player_company() = 0;
    virtual void load_small_picture(City&) = 0;
    virtual void* read_city_file(const char* name) = 0;                     // City::kFileBytes, to be released; nullptr: there is none
    virtual Map* load_map(const char* name) = 0;
    virtual void load_names(const char* name) = 0;                          // of people, instead of the present ones
    virtual void plan_event(City&) = 0;
    virtual Cell* neighbour(Map&, Cell&, int32_t direction) = 0;
    virtual Node* door_node(Map&, int32_t x, int32_t y, int32_t facing) = 0; // makes one if necessary; x, y in the view
    virtual void add_nodes_near(Map&, List&, Node&, int32_t most, int32_t distance) = 0;
    virtual void centre_view(Map&, int32_t x, int32_t y) = 0;
    virtual const char* text(CityText) = 0;
    virtual const char* name_of(Role) = 0;
    virtual void go_to(Person&, Errand, Building*) = 0;
    virtual void appear_at(Person&, Building&) = 0;
    virtual void put_at(Person&, int32_t x, int32_t y) = 0;
    virtual void put_at_entrance(Person&, Map&) = 0;
    virtual void set_state(Person&, State) = 0;
    virtual void set_job(Person&, int32_t) = 0;
    virtual void set_motion(Person&, int32_t) = 0;
    virtual void stop_motion(Person&) = 0;
    virtual bool is_walking(Person&) = 0;
    virtual void walk_about(Person&) = 0;
    virtual bool pay_exterminator(Restaurant&, float amount, bool only_if_solvent) = 0;
protected:
    ~CityPorts() = default;
};
void set_city_ports(CityPorts&);
CityPorts& city_ports();
} // namespace pc2::sim
