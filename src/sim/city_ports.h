#pragma once
#include "sim/city.h"

namespace pc2::sim {
enum class CityText { Mayor, HealthOffice, EmploymentOffice, TaxOffice, Punk, Gangster, Thug, Courier, FatMan, Celebrity, Exterminator, FlyerBoy, Cleaner };

struct Archives;
class CityPorts {
public:
    virtual int32_t visits_planned(Building&) = 0;                          // by guests, on all time zones of a day
    virtual void load_small_picture(City&) = 0;
    virtual Archives& archives() = 0;
    virtual void unknown_word(const char*) = 0;                             // in a city's text file
    virtual Map* load_map(const char* name) = 0;
    virtual void load_names(const char* name) = 0;                          // of people, instead of the present ones
    virtual void centre_view(Map&, int32_t x, int32_t y) = 0;
    virtual const char* text(CityText) = 0;
    virtual const char* name_of(Role) = 0;
    virtual bool pay_exterminator(Restaurant&, float amount, bool only_if_solvent) = 0;
protected:
    ~CityPorts() = default;
};
void set_city_ports(CityPorts&);
CityPorts& city_ports();
} // namespace pc2::sim
