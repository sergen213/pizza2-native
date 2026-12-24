#pragma once
#include "sim/list.h"
#include "sim/person.h"

namespace pc2::sim {
struct Map;
struct Supplier { int32_t freshness; };                             // of ingredients; tenths of a percent. More fields follow
// Reasons for a building site.
enum class Work : int32_t { Restaurant = 1, PoliceStation = 2, Warehouse = 3, Headquarters = 4, OtherBuilding = 5, Change = 6, Demolition = 7 };

struct City : Object {
    static constexpr int kCompanies = 6, kSuppliers = 5;
    int32_t* population() { return &field<int32_t>(0x4c); }                 // by group of guests
    float& price_level() { return field<float>(0x94); }
    int32_t* music_taste(int music) { return &field<int32_t>(0xe0 + size_t(music) * 0x20); }        // by group of guests
    int32_t* furniture_taste(int style);                                    // by group of guests
    int32_t& special() { return field<int32_t>(0x340); }                    // rule of a mission
    int32_t& proposed_days() { return field<int32_t>(0x34c); }              // these three for a new game
    int32_t* proposed_goals() { return &field<int32_t>(0x350); }            // [3]
    int32_t& number() { return field<int32_t>(0xc1c); }
    // The next ones are arrays by number of the company.
    int32_t* headquarters_level() { return &field<int32_t>(0xc20); }
    int32_t (&official_consent())[kCompanies][4] { return field<int32_t[kCompanies][4]>(0xc38); }  // percent: does the Office come when the company calls it?
    int32_t* police_attention() { return &field<int32_t>(0xc98); }          // percent; lower: raided first
    int32_t* mayor_favour() { return &field<int32_t>(0xcc8); }              // percent
    int32_t* official_favour() { return &field<int32_t>(0xd40); }           // percent; lower: inspected more often
    uint32_t* mayor_donations() { return &field<uint32_t>(0xdac); }         // every day
    int32_t& warehouses_built() { return field<int32_t>(0xdc4); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0xfa8); }
    List& buildings() { return field<List>(0xfac); }
    int32_t& unknown_10b4() { return field<int32_t>(0x10b4); }              // employees who were killed
    int32_t& police_stations() { return field<int32_t>(0x10c4); }
};
// Styles in the order of the menu: the fields have another one.
inline int32_t* City::furniture_taste(int style) {
    constexpr size_t kFields[] = {0x200, 0x240, 0x220, 0x260};
    return &field<int32_t>(kFields[style]);
}
} // namespace pc2::sim
