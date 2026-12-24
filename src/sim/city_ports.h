#pragma once
#include "sim/city.h"

namespace pc2::sim {
class CityPorts {
public:
    virtual Map* map(int32_t number) = 0;
    virtual int32_t count_buildings(City&, BuildingType) = 0;
    virtual int32_t visits_planned(Building&) = 0;                          // by guests, on all time zones of a day
    virtual int32_t player_company() = 0;
    virtual void load_small_picture(City&) = 0;
protected:
    ~CityPorts() = default;
};
void set_city_ports(CityPorts&);
CityPorts& city_ports();
} // namespace pc2::sim
