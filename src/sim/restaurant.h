#pragma once
#include "sim/building.h"
#include "sim/list.h"
#include "sim/map.h"

namespace pc2::sim {
struct Recipe;

struct Warehouse : Object {
    Ptr<Building>& building() { return field<Ptr<Building>>(0x34); }
};

// A chair, table, machine or decoration in a restaurant.
struct Furniture : Object {
    int32_t& type() { return field<int32_t>(0x04); }
    int32_t& facing() { return field<int32_t>(0x08); }
    int32_t& condition() { return field<int32_t>(0x0c); }       // percent
    int32_t& taken_by() { return field<int32_t>(0x10); }        // for a chair: id of the guest or 0
    int32_t& x() { return field<int32_t>(0x18); }               // tile
    int32_t& y() { return field<int32_t>(0x1c); }
};
// A place in the store room.
struct Stock : Object {
    static constexpr int32_t kFull = 200'000;
    int32_t& amount() { return field<int32_t>(0x00); }
    int32_t& quality() { return field<int32_t>(0x04); }
    int32_t& quality_now() { return field<int32_t>(0x08); }
    int32_t& freshness() { return field<int32_t>(0x0c); }
    float& price() { return field<float>(0x10); }
};
// A pizza that was ordered, and from that moment also a record of the sale.
struct Order : Object {
    static constexpr uint32_t kBytes = 0x30;
    Ptr<Recipe>& recipe() { return field<Ptr<Recipe>>(0x00); }
    float& price() { return field<float>(0x04); }
    int32_t& group() { return field<int32_t>(0x08); }
    int32_t& liking() { return field<int32_t>(0x0c); }          // 0..100
    int32_t& guest() { return field<int32_t>(0x10); }
    float& paid() { return field<float>(0x1c); }
    int32_t& booking() { return field<int32_t>(0x2c); }         // line of the accounts
};

struct Restaurant : Object {
    int32_t& closed() { return field<int32_t>(0x2c); }
    int32_t& company() { return field<int32_t>(0x30); }
    int32_t& city() { return field<int32_t>(0x34); }
    int32_t& supplier_key() { return field<int32_t>(0x3c); }
    int32_t& served(int group, int time_zone) { return field<int32_t>(0x44 + size_t(group * 9 + time_zone) * 4); }
    int32_t& passed_by(int group) { return field<int32_t>(0x1364 + size_t(group) * 4); } // guests who went to a competitor
    int32_t& manager_bonus() { return field<int32_t>(0x14c0); }
    int32_t& manager() { return field<int32_t>(0x14c4); }       // 0: none
    Ptr<Recipe>& daily_special() { return field<Ptr<Recipe>>(0x14dc); }
    Ptr<Map>& map() { return field<Ptr<Map>>(0x14e0); }

    // Counters of the present hour.
    int16_t& waited_too_long() { return field<int16_t>(0x16d2); }
    int16_t& missing_ingredients() { return field<int16_t>(0x16d4); }
    int16_t& no_chair() { return field<int16_t>(0x16d6); }
    int16_t& turned_away() { return field<int16_t>(0x16d8); }
    int16_t& nothing_to_order() { return field<int16_t>(0x16da); }
    int16_t& idle_cooks() { return field<int16_t>(0x16dc); }    // these and the next ones count people and seconds
    int16_t& idle_waiters() { return field<int16_t>(0x16e0); }
    int16_t& idle_errand_boys() { return field<int16_t>(0x16e2); }
    int16_t& cook_time() { return field<int16_t>(0x16e4); }
    int16_t& waiter_time() { return field<int16_t>(0x16e8); }
    int16_t& errand_boy_time() { return field<int16_t>(0x16ea); }

    Ptr<Building>& building() { return field<Ptr<Building>>(0x16f0); }
    uint8_t& shut() { return field<uint8_t>(0x16f5); }          // for the moment
    // Ids of guests, oldest order first. Errand boys have a list of their own.
    List& to_cook() { return field<List>(0x1728); }
    List& to_serve() { return field<List>(0x1744); }
    List& to_deliver() { return field<List>(0x1760); }

    int32_t& music_rating(int group) { return field<int32_t>(0x181c + size_t(group) * 4); }

    uint8_t& official_expected(int office) { return field<uint8_t>(0x1880 + size_t(office)); }
    int32_t& visits_by_punks() { return field<int32_t>(0x1884); }
    int32_t& visits_by_thugs() { return field<int32_t>(0x1888); }
    int32_t& visits_by_couriers() { return field<int32_t>(0x188c); }
    int32_t& visits_by_gangsters() { return field<int32_t>(0x1890); }
    int32_t& lost_to(int group, int company) { return field<int32_t>(0x18d8 + size_t(group * 6 + company) * 4); }
    List& store() { return field<List>(0x1998); }               // of Stock
    int32_t& kitchen_stopped() { return field<int32_t>(0x1a24); } // no pizza can be made at the moment
    Stock* stock(int32_t place) { return store().at<Stock>(place); }
};
} // namespace pc2::sim
