#pragma once
#include "sim/list.h"

namespace pc2::sim {
// What a building is used for, named as in the game's texts. Only those that rules mention.
enum class BuildingType : int32_t {
    Residence = 0, School = 1, DepartmentStore = 2, Dock = 3, Cinema = 4, Playground = 5, Pavilion = 6, Residence2 = 7, Pub = 8, University = 9,
    Office = 0x0a, SpecialBuilding = 0x0b, Factory = 0x0c, Bank = 0x0d, Hotel = 0x0e, Pizzeria = 0x0f, Police = 0x11, Church = 0x12, Supplier = 0x13,
    Jail = 0x17, Stadium = 0x18, Administration = 0x19, AnyBuilding = 0x1a, Headquarters = 0x1c, Opera = 0x21, TrainStation = 0x22,
};

struct Building : Object {
    BuildingType& type() { return field<BuildingType>(0x04); }
    int32_t& company() { return field<int32_t>(0x08); }
    int32_t& mark() { return field<int32_t>(0x0c); }            // police stations: number of a raid; ruins to be: kExploding
    static constexpr int32_t kExploding = 0x12378d6;
    int32_t& city() { return field<int32_t>(0x28); }
    int32_t& premises() { return field<int32_t>(0x2c); }        // id of the restaurant or warehouse in here
    int32_t& free_plot() { return field<int32_t>(0x4c); }
    int32_t& ruin() { return field<int32_t>(0x50); }
    int32_t& node() { return field<int32_t>(0x54); }
    List& visitors() { return field<List>(0x78); }              // ids of people
    int32_t& destroyed() { return field<int32_t>(0x94); }       // or about to be
};
} // namespace pc2::sim
