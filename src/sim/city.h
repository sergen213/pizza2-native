#pragma once
#include "sim/building.h"
#include "sim/employee.h"
#include "sim/list.h"
#include "sim/stream.h"
#include "sim/warehouse.h"

namespace pc2::sim {
struct Applicant { Ptr<Employee> employee; int32_t place; };                // somebody who looks for work

// Reasons for a building site.
enum class Work : int32_t { Restaurant = 1, PoliceStation = 2, Warehouse = 3, Headquarters = 4 };

struct City : Object {
    float& rents() { return field<float>(0x8c); }                           // factor
    float& price_level() { return field<float>(0x94); }
    float& wealth() { return field<float>(0x98); }
    // Midday temperature of a quarter of the year. The original reads the lowest byte of an integer in most places.
    int8_t noon_temperature(int quarter) { return int8_t(field<int32_t>(size_t(0xa4 + quarter * 4))); }
    int32_t* music_taste(int music) { return &field<int32_t>(size_t(0xe0 + music * 0x20)); }        // how much every group of guests likes it, 0..8
    int32_t* furniture_taste(int style) { return &field<int32_t>(size_t(0x200 + style * 0x20)); }   // the same
    int32_t& taste(int32_t kind, int32_t group) { return field<int32_t>(0x280 + size_t((kind - 1) * 8 + group) * 4); } // kind of ingredient, from 1
    int32_t& special() { return field<int32_t>(0x340); }                    // rule of a mission
    static constexpr int kCompanies = 6, kGuestGroups = 8;
    static constexpr uint32_t kFileBytes = 0xc18;
    void* file() { return &field<uint8_t>(0x04); }                          // what the city's text file says, kFileBytes
    const char* short_name() { return &field<char>(0x44); }
    int32_t& population() { return field<int32_t>(0x48); }
    int32_t* share() { return &field<int32_t>(0x4c); }                      // of each group of guests in the population, percent
    int32_t& number() { return field<int32_t>(0xc1c); }
    // The next ones are arrays by number of the company.
    int32_t* headquarters_level() { return &field<int32_t>(0xc20); }
    int32_t (&official_consent())[kCompanies][4] { return field<int32_t[kCompanies][4]>(0xc38); }  // percent
    int32_t* police_attention() { return &field<int32_t>(0xc98); }          // percent
    int32_t* police_donations() { return &field<int32_t>(0xcb0); }
    int32_t* mayor_favour() { return &field<int32_t>(0xcc8); }              // percent, by number of the company
    int32_t (&events())[4][kCompanies] { return field<int32_t[4][kCompanies]>(0xce0); }
    int32_t* official_favour() { return &field<int32_t>(0xd40); }           // percent
    int32_t* violations() { return &field<int32_t>(0xd58); }                // 12, found by officials
    int32_t* inspections() { return &field<int32_t>(0xd88); }               // 9
    uint32_t* mayor_donations() { return &field<uint32_t>(0xdac); }
    int32_t& warehouses_built() { return field<int32_t>(0xdc4); }
    static constexpr int32_t kSuppliers = 5;
    Supplier* suppliers() { return &field<Supplier>(0xdc8); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }                      // nullptr: not loaded
    List& buildings() { return field<List>(0xfac); }
    List& applicants() { return field<List>(0xfc8); }                       // of Applicant

    static constexpr int kFavourites = 6, kSquads = 5;
    int32_t* favourites() { return &field<int32_t>(0xfe4); }                // numbers of ingredients, kFavourites for each group
    int32_t& unknown_10a4() { return field<int32_t>(0x10a4); }
    int32_t& people_killed() { return field<int32_t>(0x10ac); }
    int32_t& gangsters_jailed() { return field<int32_t>(0x10b0); }
    int32_t& unknown_10b4() { return field<int32_t>(0x10b4); }
    int32_t& fire_bombs() { return field<int32_t>(0x10b8); }
    int32_t& event() { return field<int32_t>(0x10bc); }                     // in the stadium
    int32_t& police_stations() { return field<int32_t>(0x10c4); }
    int32_t& hours_to_fashion() { return field<int32_t>(0x10c8); }          // until taste changes
    int32_t& hours_to_change() { return field<int32_t>(0x10cc); }           // until buildings and trends change
    struct PoliceSquad { int32_t state, restaurant, officers, killed, returned; uint8_t unknown_14, has_station, reserved[2]; };
    PoliceSquad* squads() { return &field<PoliceSquad>(0x10d0); }
    int32_t* contest() { return &field<int32_t>(0x1148); }                  // of bakers: group, hours, prize, duration

    // --- Beginning: city_beginning.cpp
    void create(char* file_name);                                           // without extension
    void create_buildings();                                                // from the pictures on the map
    void populate(int32_t population, int32_t gangsters);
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

    // --- People for a purpose: city_beginning.cpp
    Person* send_to(Restaurant&, Role);                                     // is there at once
    Person* start_explosion(int32_t kind, Building&);
    bool send_exterminator(int32_t kind, Restaurant&);                      // 1: a cheap one, who always comes; false: too expensive
    void send_cleaner(Restaurant&);
    void send_flyer_boy(Restaurant&);
    static void call_flyer_boy_home(Restaurant&);

    // --- People who look for work: employee.cpp
    Applicant* add_new_applicant(Profession);                               // Any: one of the four
    Applicant* find_applicant(const Employee*);
    int32_t count_applicants(Profession);
    List* applicants_for(Profession);                                       // the caller deletes the list; nullptr: nobody
    bool remove_applicant(Employee*);                                       // may bring another one
};
} // namespace pc2::sim
