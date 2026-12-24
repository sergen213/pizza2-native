#pragma once
#include "sim/employee.h"
#include "sim/list.h"

namespace pc2::sim {
struct Building;
struct Map;
struct Recipe;
constexpr int kGuestTypes = 8;
constexpr int kSlots = 8;           // of three hours each: the day in all statistics

// What happened within three hours. Arrays over jobs have the order of Profession.
struct SlotReport {
    int32_t pressure;
    int16_t guests, guests_by_type[kGuestTypes];
    int16_t waited_too_long, missing_ingredients, no_seat, turned_away, no_menu;
    int16_t idle[4], present[4];    // steps
    int16_t steps;
    uint8_t complete, unused;
};
static_assert(sizeof(SlotReport) == 0x34);
using DayReport = SlotReport[kSlots];

struct Restaurant : Object {
    enum Warning : int32_t { StaffMissing = 0x02, EquipmentMissing = 0x04, StoreChecked = 0x08, OwnPizzaChecked = 0x10, PizzaMissing = 0x20 };
    // Waits until all guests have left. A later one replaces those before it.
    enum Change : int32_t { NoChange = 0, Clear = 1, FurnishBySize = 2, Furnish = 3, FurnishAs = 4, Enlarge = 5, Hold = 6, BlowUp = 7 };
    char* name() { return &field<char>(0x04); }
    int32_t& style() { return field<int32_t>(0x24); }           // of the furniture that a computer player chose, 0..3; kBare: only walls and floor
    int32_t& warnings() { return field<int32_t>(0x28); }
    int32_t& pending_change() { return field<int32_t>(0x2c); }
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }
    int32_t& size() { return field<int32_t>(0x38); }            // 0..2
    int32_t& number() { return field<int32_t>(0x3c); }          // within the company
    int32_t& opened_on() { return field<int32_t>(0x40); }
    int32_t& price_percent() { return field<int32_t>(0x14a8); }
    int32_t& price_extra() { return field<int32_t>(0x14ac); }
    int32_t& rent() { return field<int32_t>(0x14b0); }          // for a day
    int32_t& stars() { return field<int32_t>(0x14b4); }         // 0..5
    int32_t& haggling() { return field<int32_t>(0x14c0); }
    Ptr<Employee>& manager() { return field<Ptr<Employee>>(0x14c4); }
    int32_t& least_freshness() { return field<int32_t>(0x14c8); }
    int32_t& least_condition() { return field<int32_t>(0x14cc); }
    int32_t& courtesy() { return field<int32_t>(0x14d0); }
    int32_t& staff_pressure() { return field<int32_t>(0x14d4); }
    int32_t& music() { return field<int32_t>(0x14d8); }         // 0..8, -1: silence
    Ptr<Recipe>& own_pizza() { return field<Ptr<Recipe>>(0x14dc); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }
    List& staff() { return field<List>(0x1500); }               // of Shift
    DayReport& reports() { return field<DayReport>(0x151c); }   // of the last day
    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    uint8_t& bought() { return field<uint8_t>(0x16f4); }        // 0: rented
    uint8_t& closed() { return field<uint8_t>(0x16f5); }        // for rebuilding
    List& furniture() { return field<List>(0x16f8); }
    int32_t& menu_rated() { return field<int32_t>(0x1714); }    // the ratings of the menu are up to date
    int32_t& room_rated() { return field<int32_t>(0x1718); }
    uint8_t* official_expected() { return &field<uint8_t>(0x1880); } // by office
    int32_t& computer_plans() { return field<int32_t>(0x1894); }
    static constexpr int32_t kPlansStaff = 0x02, kPlansPrices = 0x20;
    static constexpr int kBare = 4;
    int32_t& flooring() { return field<int32_t>(0x19fc); }
    int32_t& wallpaper() { return field<int32_t>(0x1a00); }
    int32_t& walls() { return field<int32_t>(0x1a04); }
    uint8_t* open_hours() { return &field<uint8_t>(0x1a08); }   // [24]: a cook is at work
    Ptr<List>& rivals() { return field<Ptr<List>>(0x1a28); }    // of NearbyBuilding
};
struct NearbyBuilding { int32_t building; int32_t distance; };  // place in the city's list
} // namespace pc2::sim
