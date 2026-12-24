#pragma once
#include "sim/list.h"

namespace pc2::sim {
struct Advertising;

// What a building is used for, named as in the game's texts.
enum class BuildingType : int32_t {
    Any = -1,
    Residence = 0, School = 1, DepartmentStore = 2, Dock = 3, Cinema = 4, Playground = 5, Pavilion = 6, OtherResidence = 7, Pub = 8,
    University = 9, Office = 0x0a, SpecialBuilding = 0x0b, Factory = 0x0c, Bank = 0x0d, Hotel = 0x0e, Restaurant = 0x0f, Warehouse = 0x10,
    Police = 0x11, Church = 0x12, Supplier = 0x13, EmptyRestaurant = 0x14, EmptyRestaurant2 = 0x15, EmptyRestaurant3 = 0x16,
    Jail = 0x17, Stadium = 0x18, Administration = 0x19, BuildingSite = 0x1a, Poster = 0x1b, Headquarters = 0x1c,
    EmptyWarehouse = 0x1d, EmptyWarehouse2 = 0x1e, EmptyWarehouse3 = 0x1f, UndergroundStation = 0x20, Opera = 0x21, TrainStation = 0x22, Ruin = 0x23,
};

// Numbers of the pictures in the map's library. Each stands for four, one for every direction in which a building can face; the
// buildings with a size have such a group of four for every size.
namespace building_sprite {
constexpr int32_t kDirections = 4;
constexpr int32_t kHeadquartersSite = 0x7e4, kSite = 0x7fc, kWarehouseSite = 0x800, kRestaurantSite = 0x80c, kPoliceSite = 0x818,
    kHeadquarters = 0x81c, kWarehouse = 0x834, kRestaurant = 0x858, kRuin = 0x864, kSupplier = 0x959, kPolice = 0x975, kPoliceClosed = 0x979;
constexpr int32_t of_size(int32_t smallest, int32_t size) { return smallest + size * kDirections; }
}

struct Building : Object {
    BuildingType& type() { return field<BuildingType>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }             // number of the owner or -1
    int32_t& station() { return field<int32_t>(0x0c); }             // police: number of the station; of any other building a mark or -1
    int32_t& sprite() { return field<int32_t>(0x20); }
    int32_t& place() { return field<int32_t>(0x24); }               // cell of the map
    int32_t& city() { return field<int32_t>(0x28); }                // id
    int32_t& premises() { return field<int32_t>(0x2c); }            // id of the restaurant or warehouse in here or -1
    BuildingType& next_type() { return field<BuildingType>(0x30); } // these two from when the building work is done
    int32_t& next_sprite() { return field<int32_t>(0x34); }
    int32_t& hours_of_work() { return field<int32_t>(0x38); }       // that are left
    int32_t& facing() { return field<int32_t>(0x48); }              // 0..3, -1: not an address where anybody goes
    int32_t& for_rent() { return field<int32_t>(0x4c); }
    int32_t& for_sale() { return field<int32_t>(0x50); }
    int32_t& door() { return field<int32_t>(0x54); }                // node of the footpaths or -1
    Ptr<Advertising>& advertising() { return field<Ptr<Advertising>>(0x74); }
    int32_t& counter() { return field<int32_t>(0x98); }             // for work

    // The pictures of a group have another order than the directions.
    int32_t direction_in_sprites() {
        constexpr int32_t kOrder[building_sprite::kDirections] = {3, 0, 1, 2};
        return facing() < 0 || facing() >= building_sprite::kDirections ? facing() : kOrder[facing()];
    }
    int32_t sprite_from(int32_t group) { return group + direction_in_sprites(); }
};
} // namespace pc2::sim
