#pragma once
#include "sim/building.h"
#include "sim/employee.h"
#include "sim/list.h"
#include "sim/stream.h"

namespace pc2::sim {
struct Applicant { Ptr<Employee> employee; int32_t place; };                // somebody who looks for work

// Reasons for a building site.
enum class Work : int32_t { Restaurant = 1, PoliceStation = 2, Warehouse = 3, Headquarters = 4 };

struct City : Object {
    float& rents() { return field<float>(0x8c); }                           // factor
    float& price_level() { return field<float>(0x94); }
    float& wealth() { return field<float>(0x98); }
    int32_t& taste(int32_t kind, int32_t group) { return field<int32_t>(0x280 + size_t((kind - 1) * 8 + group) * 4); } // kind of ingredient, from 1
    int32_t& special() { return field<int32_t>(0x340); }                    // rule of a mission
    int32_t& number() { return field<int32_t>(0xc1c); }
    int32_t* mayor_favour() { return &field<int32_t>(0xcc8); }              // percent, by number of the company
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }                      // nullptr: not loaded
    List& buildings() { return field<List>(0xfac); }
    List& applicants() { return field<List>(0xfc8); }                       // of Applicant

    void load(Reader&);                                                     // city_load.cpp
    void find_stations();

    // --- Buildings: city_prices.cpp
    int32_t count(BuildingType);                                            // also those that are going to be one
    List* buildings_of(BuildingType, Building* except, bool for_sale);      // with an address. The caller deletes the lists
    List* phoning_buildings();
    List* empty_restaurants();
    List* empty_warehouses();
    struct Neighbourhood { int32_t residences = 0, others = 0; bool has_station = false; };
    Neighbourhood neighbourhood(Building&);
    struct Quote { int32_t rent = 0, price = 0, conversion = 0; bool has_station = false; }; // rent and price 0: not to be had this way
    Quote quote(Building&, Work, int32_t company);                          // price: everything together
    int32_t resale_value(Building&, int32_t size);
    int32_t extension_cost(Work, int32_t level);

    // --- People who look for work: employee.cpp
    Applicant* add_new_applicant(Profession);                               // Any: one of the four
    Applicant* find_applicant(const Employee*);
    int32_t count_applicants(Profession);
    List* applicants_for(Profession);                                       // the caller deletes the list; nullptr: nobody
    bool remove_applicant(Employee*);                                       // may bring another one
};
} // namespace pc2::sim
