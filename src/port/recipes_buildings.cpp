// Buildings, what they cost, and warehouses.
#include "port/guest_io.h"
#include "port/recipes.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kSpriteLibrary = 0x57c5cc;
constexpr uint32_t kWarehouseView = 0x264;      // window, in the game
constexpr uint32_t kAdvertisingBytes = 0x20, kAll = uint32_t(-1);
template <class T> uint32_t at(T& object) { return to_guest(&object); }
template <class T> uint32_t at(T* object) { return to_guest(object); }
addr game_at() { return at(sim::game()); }

struct BuildingAdapter final : sim::BuildingPorts {
    static sim::Rect placed(sim::Map& m, sim::Cell& c, addr sprite, const int32_t (&painted)[4]) {
        int32_t* const p = &scratch<int32_t>();
        thiscall(0x4ed780, at(m), {at(c), sprite, at(p), at(p + 1)});
        const int32_t x = p[0] + painted[0], y = p[1] + painted[1];
        return {x, y, x + painted[2], y + painted[3]};
    }
    int32_t number_of(sim::Map& m) override { return int32_t(thiscall(0x4eacb0, ref<addr>(kSpriteLibrary), {at(m)})); }
    sim::Advertising* new_advertising(int32_t kind) override { return ptr<sim::Advertising>(thiscall(0x4e4340, at(sim::host().allocate(kAdvertisingBytes)), {uint32_t(kind)})); }
    sim::Advertising* load_advertising(sim::Reader& r) override {
        return ptr<sim::Advertising>(thiscall(0x4e4370, at(sim::host().allocate(kAdvertisingBytes)), {static_cast<FileReader&>(r).stream()}));
    }
    void save_advertising(sim::Advertising& a, sim::Writer& w) override { thiscall(0x4e43f0, at(a), {static_cast<FileWriter&>(w).stream()}); }
    void delete_advertising(sim::Advertising& a) override { thiscall(ref<addr>(ref<addr>(at(a))), at(a), {1}); }
    int32_t colour_of(sim::Company& c) override { return int32_t(thiscall(0x4e2250, at(c))); }
    void show_colour(sim::Map& m, int32_t place, int32_t colour) override { thiscall(0x4f5770, at(m), {uint32_t(place), uint32_t(colour)}); }
    void show_company_sign(sim::City& city, sim::Building& b, sim::Company& c, bool on) override { thiscall(0x4dc420, at(city), {on, at(b), at(c)}); }
    void light(sim::Map& m, int32_t place, uint8_t lights) override { thiscall(0x4f57a0, at(m), {uint32_t(place), lights}); }
    void redraw(sim::Map& m, sim::Cell& c) override { thiscall(0x4ee370, at(m), {at(c), 1}); }
    void redraw(sim::Map& m, const sim::Rect& r) override { thiscall(0x4f43c0, at(m), {at(&(scratch<sim::Rect>() = r))}); }
    void drop_animations(sim::Map& m, sim::Layer& l) override { thiscall(0x4eeef0, at(m), {at(l)}); }
    void load_animations(sim::Map& m, int32_t sprite, sim::Layer& l) override { thiscall(0x4eef40, at(m), {uint32_t(sprite), at(l)}); }
    sim::Rect cell_area(sim::Map& m, sim::Cell& c) override { sim::Rect& r = scratch<sim::Rect>(); thiscall(0x4f5990, at(m), {at(c), at(r)}); return r; }
    sim::Rect object_area(sim::Map& m, sim::Cell& c) override {
        int32_t* const size = &scratch<int32_t>();
        const addr sprite = thiscall(0x4ed880, at(m), {at(c), at(size), at(size + 1)});
        return placed(m, c, sprite, {0, 0, size[0], size[1]});
    }
    bool sprite_area(sim::Map& m, sim::Cell& c, int32_t number, sim::Rect& area) override {
        const addr sprite = thiscall(0x4eab50, ref<addr>(kSpriteLibrary), {uint32_t(number)});
        if (!sprite) return false;
        int32_t* const p = &scratch<int32_t>();
        thiscall(0x53d100, sprite, {at(p), at(p + 1)});         // where the painted part begins
        thiscall(0x53d090, sprite, {at(p + 2), at(p + 3)});     // and its size
        area = placed(m, c, sprite, {p[0], p[1], p[2], p[3]});
        return true;
    }
    sim::Rect visible_part(sim::Map& m) override { sim::Rect& r = scratch<sim::Rect>(); thiscall(0x4f5c20, at(m), {at(r)}); return r; }
    void show_place(sim::Map& m, int32_t x, int32_t y) override {
        int32_t* const p = &scratch<int32_t>();
        p[0] = x;
        p[1] = y;
        thiscall(0x4f3490, at(m), {at(p), at(p + 1)});          // from the middle of the view to its corner
        thiscall(0x48b8a0, game_at(), {at(m), uint32_t(p[0]), uint32_t(p[1])});
    }
    void update_label(sim::Building& b) override { thiscall(0x4d2600, at(b)); }
    bool is_gone(sim::Person* p) override { return thiscall(0x50dbd0, at(p)); }
    void set_bubble(sim::Person& p, sim::Bubble b) override { thiscall(0x507550, at(p), {uint32_t(b)}); }
    void end_search(sim::Person& p) override { thiscall(0x504a90, at(p), {0}); }
    void follow_plan(sim::Person& p, sim::Building* b) override { thiscall(0x507e20, at(p), {6, at(b)}); }
    void replace_in_plans(sim::Building& b) override { thiscall(0x48b420, game_at(), {at(b)}); }
    void send_visitors_away(sim::Building& b) override { thiscall(0x48b500, game_at(), {at(b)}); }
} g_buildings;

struct WarehouseAdapter final : sim::WarehousePorts {
    static void send(uint32_t message) { if (const addr view = ref<addr>(game_at() + kWarehouseView)) thiscall(0x5301c0, view, {message, 0x23, 0}); }
    void notify(Notice n) override {
        send(0xfffe79e4);
        if (n == Notice::Supplier) send(0xfffe79a7);
    }
    sim::Supplier* supplier(sim::City& c, int32_t index) override { return ptr<sim::Supplier>(thiscall(0x4da630, at(c), {uint32_t(index)})); }
    float stock_price(sim::Company& c, sim::City& city, sim::Supplier& s) override { thiscall(0x4e2410, at(c), {at(city), at(s)}); return float(take_float()); }
    double value_of(sim::Stock& s, sim::Company& c) override { thiscall(0x48c060, game_at(), {at(s), at(c)}); return take_float(); }
    void pay(sim::Restaurant& r, sim::Warehouse::Cost kind, float amount) override { thiscall(0x477e40, at(r), {uint32_t(kind), bits(amount), 0, kAll}); }
    void pay(sim::Company& c, sim::Warehouse::Cost kind, float amount) override { thiscall(0x4e0b60, at(c), {uint32_t(kind), bits(amount), 0, kAll}); }
    void earn_from_stock(sim::Company& c, float amount) override { thiscall(0x4e0b60, at(c), {12, bits(amount), 0, kAll}); }
    bool is_delivery_on_its_way(sim::Building& to) override { return int32_t(thiscall(0x48a130, game_at(), {uint32_t(sim::Job::DeliverStock), uint32_t(sim::Role::Supplier), at(to), kAll})) > 0; }
    void send_suppliers(sim::City& c, sim::Warehouse& w, int32_t from_place) override {
        const addr from = thiscall(0x4d7600, at(c), {uint32_t(from_place)});
        thiscall(0x4dc1a0, at(c), {at(w), from});
    }
} g_warehouses;

sim::Building& building(const Call& c) { return ref<sim::Building>(c.r.ecx); }
sim::City& city(const Call& c) { return ref<sim::City>(c.r.ecx); }
sim::Warehouse& warehouse(const Call& c) { return ref<sim::Warehouse>(c.r.ecx); }
void create_building(Call& c) {
    if (c.args[0]) { FileReader r(c.args[0]); building(c).load(r); }
    else building(c).create();
    c.r.eax = c.r.ecx;
}
void create_warehouse(Call& c) {
    if (c.args[0]) {
        warehouse(c).stock().create(0);
        warehouse(c).vtable() = sim::host().vtable(sim::Class::Warehouse);
        FileReader r(c.args[0]);
        warehouse(c).load(r);
    } else warehouse(c).create();
    c.r.eax = c.r.ecx;
}
void create_saved_city(Call& c) {
    city(c).buildings().create(0);
    city(c).applicants().create(0);
    city(c).vtable() = sim::host().vtable(sim::Class::City);
    FileReader r(c.args[0]);
    city(c).load(r);
    thiscall(0x4d4880, c.r.ecx);                // the small picture a second time, as the original does
    c.r.eax = c.r.ecx;
}
void neighbourhood(Call& c) {
    const auto n = city(c).neighbourhood(ref<sim::Building>(c.args[0]));
    ref<int32_t>(c.args[1]) = n.residences;
    ref<int32_t>(c.args[2]) = n.others;
    ref<int32_t>(c.args[3]) = n.has_station;
}
void quote(Call& c) {
    const auto q = city(c).quote(ref<sim::Building>(c.args[0]), sim::Work(c.args[1]), int32_t(c.args[4]));
    ref<int32_t>(c.args[2]) = q.rent;
    ref<int32_t>(c.args[3]) = q.price;
    if (c.args[5]) ref<int32_t>(c.args[5]) = q.has_station;
    c.r.eax = uint32_t(q.conversion);
}
void charge(Call& c) { warehouse(c).charge(std::bit_cast<float>(c.args[0]), uint8_t(c.args[1]) ? sim::Warehouse::Cost::Rent : sim::Warehouse::Cost::Delivery); }

constexpr Replacement kFunctions[] = {
    {0x4d1cb0, "create building", {0x6a, 0xff, 0x68, 0x16, 0x8d}, create_building, 4, true},
    {0x4d1fe0, "save building", {0x51, 0x53, 0x56, 0x8b, 0x74}, [](Call& c) { FileWriter w(c.args[0]); building(c).save(w); }, 4, true},
    native<&sim::Building::destroy>(0x4d2200, "destroy building", {0x6a, 0xff, 0x68, 0x56, 0x8d}),
    native<&sim::Building::set_door>(0x4d2280, "set door", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Building::any_door>(0x4d22c0, "any door", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Building::x>(0x4d2320, "middle of building, x", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}, false),
    native<&sim::Building::y>(0x4d2360, "middle of building, y", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}, false),
    native<&sim::Building::show>(0x4d23b0, "show building", {0x83, 0xec, 0x08, 0x56, 0x8b}),
    native<&sim::Building::change_to>(0x4d2420, "change building", {0x83, 0xec, 0x20, 0x56, 0x57}),
    native<&sim::Building::enter>(0x4d28f0, "enter building", {0x53, 0x55, 0x8b, 0x6c, 0x24}),
    native<&sim::Building::leave>(0x4d2960, "leave building", {0x53, 0x56, 0x57, 0x8b, 0x7c}),
    native<&sim::Building::strike_off>(0x4d29d0, "strike off visitor", {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&sim::Building::create_advertising>(0x4d2a00, "create advertising", {0x6a, 0xff, 0x68, 0x6b, 0x8d}),
    native<&sim::Building::visitor>(0x4d2a60, "visitor", {0x8b, 0x44, 0x24, 0x04, 0x6a}, false),
    {0x4d2a90, "remove visitor", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) { c.r.eax = building(c).visitors().remove(int32_t(c.args[0])); }, 4, false},
    native<&sim::Building::visitor_with>(0x4d2aa0, "visitor with role", {0x53, 0x56, 0x57, 0x8b, 0xf9}),
    native<&sim::Building::count_visitors>(0x4d2ae0, "count visitors", {0x53, 0x8b, 0xd9, 0x55, 0x57}),
    native<&sim::Building::set_sprite>(0x4d2b40, "set sprite of building", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Building::set_price>(0x4d2b90, "set price of building", {0x56, 0x8b, 0xf1, 0xe8, 0xe8}),
    native<&sim::Building::show_signs>(0x4d2d10, "show signs of building", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Building::hide_signs>(0x4d2d80, "hide signs of building", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Building::has_signs>(0x4d2e10, "has signs", {0x8b, 0x41, 0x24, 0x8b, 0x4c}, false),
    native<&sim::Building::looks_like_empty_restaurant>(0x4d2e40, "looks like empty restaurant", {0x8b, 0x41, 0x20, 0x3d, 0x4c}, false),
    native<&sim::Building::looks_like_empty_warehouse>(0x4d2e60, "looks like empty warehouse", {0x8b, 0x41, 0x20, 0x3d, 0x40}, false),
    native<&sim::Building::size_by_sprite>(0x4d2e80, "size of building", {0x8b, 0x49, 0x20, 0x83, 0xc8}, false),
    native<&sim::Building::evict>(0x4d2f10, "evict", {0x53, 0x8b, 0xd9, 0x8b, 0x0d}),
    native<&sim::Building::set_phone_progress>(0x4d2fa0, "progress of call", {0x8b, 0x41, 0x24, 0x8b, 0x4c}),
    native<&sim::Building::can_be_bought>(0x4d2fd0, "can be bought", {0x56, 0x8b, 0xf1, 0x8b, 0x0d}),
    native<&sim::Building::set_owner>(0x4d3020, "set owner of building", {0x8b, 0x44, 0x24, 0x08, 0x56}),
    native<&sim::Building::is_inside_city>(0x4d3080, "is inside city", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    {0x4d31b0, "middle of building", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { sim::Map& shown = *sim::game().city(sim::game().current_city())->map(); ref<int32_t>(c.args[0]) = building(c).middle_x(shown); ref<int32_t>(c.args[1]) = building(c).middle_y(shown); }, 8, true},
    {0x4d4800, "create saved city", {0x6a, 0xff, 0x68, 0x2c, 0x8e}, create_saved_city, 4, true},
    native<&sim::City::find_stations>(0x4d5940, "find stations", {0x55, 0x56, 0x57, 0x6a, 0x00}),
    native<&sim::City::buildings_of>(0x4d59c0, "buildings of type", {0x6a, 0xff, 0x68, 0xdb, 0x8f}),
    native<&sim::City::phoning_buildings>(0x4d5ab0, "phoning buildings", {0x6a, 0xff, 0x68, 0xfb, 0x8f}),
    native<&sim::City::empty_restaurants>(0x4d5b90, "empty restaurants", {0x6a, 0xff, 0x68, 0x1b, 0x90}),
    native<&sim::City::empty_warehouses>(0x4d5c40, "empty warehouses", {0x6a, 0xff, 0x68, 0x3b, 0x90}),
    {0x4d5cf0, "neighbourhood", {0x83, 0xec, 0x08, 0x53, 0x8b}, neighbourhood, 16, true},
    {0x4d5dd0, "quote", {0x55, 0x8b, 0xec, 0x83, 0xe4}, quote, 24, true},
    native<&sim::City::resale_value>(0x4d6260, "resale value", {0x81, 0xec, 0x18, 0x01, 0x00}),
    native<&sim::City::extension_cost>(0x4d6390, "cost of extension", {0x8b, 0x44, 0x24, 0x04, 0xd9}),
    {0x4d6cb0, "load city", {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) { FileReader r(c.args[0]); city(c).load(r); }, 4, true},
    {0x513c90, "create warehouse", {0x6a, 0xff, 0x68, 0xfb, 0xa4}, create_warehouse, 4, true},
    {0x513d50, "load warehouse", {0x51, 0x53, 0x55, 0x56, 0x8b}, [](Call& c) { FileReader r(c.args[0]); warehouse(c).load(r); }, 4, true},
    {0x513e50, "save warehouse", {0x51, 0x53, 0x56, 0x8b, 0x74}, [](Call& c) { FileWriter w(c.args[0]); warehouse(c).save(w); }, 4, true},
    native<&sim::Warehouse::age>(0x513f50, "age stock", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Warehouse::destroy>(0x513fe0, "destroy warehouse", {0xc7, 0x01, 0x00, 0xc7, 0x55}),
    native<&sim::Warehouse::sell_stock>(0x513ff0, "sell stock", {0x83, 0xec, 0x08, 0x53, 0x55}),
    native<&sim::Warehouse::remove_customer>(0x514080, "remove customer", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Warehouse::customer_index>(0x5140b0, "index of customer", {0x8b, 0x54, 0x24, 0x04, 0x33}, false),
    native<&sim::Warehouse::pay_rent>(0x5140e0, "rent of warehouse", {0x8a, 0x41, 0x3c, 0x84, 0xc0}),
    {0x514100, "charge customers", {0x51, 0x53, 0x55, 0x56, 0x8b}, charge, 8, true},
    native<&sim::Warehouse::add_customer>(0x5141c0, "add customer", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Warehouse::supplies>(0x514220, "supplies restaurant", {0x8b, 0x44, 0x24, 0x04, 0x50}, false),
    native<&sim::Warehouse::count_customers>(0x514240, "count customers", {0x33, 0xc0, 0x83, 0xc1, 0x60}, false),
    native<&sim::Warehouse::share_of>(0x514260, "share of customer", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Warehouse::take>(0x5142c0, "take stock", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    native<&sim::Warehouse::capacity>(0x514320, "capacity of warehouse", {0x8b, 0x41, 0x2c, 0x8d, 0x04}, false),
    native<&sim::Warehouse::restock>(0x514330, "restock warehouse", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Warehouse::choose_supplier>(0x514450, "choose supplier", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
    native<&sim::Warehouse::freshness>(0x5144a0, "freshness of stock", {0x53, 0x8b, 0x59, 0x58, 0x56}),
    native<&sim::Warehouse::fill_percent>(0x5144f0, "fill of warehouse", {0x56, 0x8b, 0x71, 0x58, 0xe8}, false),
    native<&sim::Warehouse::order_if_empty>(0x514510, "order stock", {0x56, 0x8b, 0xf1, 0xe8, 0xd8}),
};
} // namespace
std::span<const Replacement> building_functions() { return kFunctions; }
void set_building_ports() {
    sim::set_building_ports(g_buildings);
    sim::set_warehouse_ports(g_warehouses);
}
} // namespace pc2::port
