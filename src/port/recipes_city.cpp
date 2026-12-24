// The beginning of a city, its people and its cars.
#include "port/guest_io.h"
#include "port/recipes.h"
#include "sim/car.h"
#include "sim/city_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/restaurant.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kArchives = 0x57c5d8, kNames = 0x57ba10;
constexpr uint32_t kMapBytes = 0x10178, kNameTableBytes = 0x18, kAll = uint32_t(-1);
template <class T> uint32_t at(T& object) { return to_guest(&object); }
template <class T> uint32_t at(T* object) { return to_guest(object); }
addr game_at() { return at(sim::game()); }
uint32_t text_at(const char* text) { return at(std::strcpy(&scratch<char>(), text)); }

struct CityAdapter final : sim::CityPorts {
    int32_t count_buildings(sim::City& c, sim::BuildingType t) override { return int32_t(thiscall(0x4d8780, at(c), {uint32_t(t)})); }
    int32_t visits_planned(sim::Building& b) override { return int32_t(thiscall(0x48cdd0, game_at(), {at(b), at(scratch<int32_t[8][8]>())})); }
    int32_t player_company() override { return int32_t(thiscall(0x482820, game_at())); }
    void load_small_picture(sim::City& c) override { thiscall(0x4d4880, at(c)); }
    void* read_city_file(const char* name) override { return ptr(call(0x4db430, {ref<addr>(kArchives), text_at(name)})); }
    sim::Map* load_map(const char* name) override {
        sim::SpriteLibrary& library = sim::map_ports().library();
        auto* const map = ptr<sim::Map>(thiscall(0x4eb0f0, at(sim::host().allocate(kMapBytes)), {at(library), text_at(name)}));
        library.maps().add(map);
        return map;
    }
    void load_names(const char* name) override {
        if (const addr old = ref<addr>(kNames)) thiscall(ref<addr>(ref<addr>(old)), old, {1});
        const addr memory = at(sim::host().allocate(kNameTableBytes));
        ref<addr>(kNames) = thiscall(0x402cf0, memory, {ref<addr>(kArchives), text_at(name), 0});
    }
    void plan_event(sim::City& c) override { thiscall(0x4dca00, at(c)); }
    void centre_view(sim::Map& m, int32_t x, int32_t y) override {
        int32_t* const p = &scratch<int32_t>();
        p[0] = x;
        p[1] = y;
        thiscall(0x4f3490, at(m), {at(p), at(p + 1)});
        m.move_view(p[0], p[1]);
    }
    const char* text(sim::CityText t) override {
        constexpr addr kTexts[] = {0x581064, 0x581fe8, 0x582aec, 0x582fbc, 0x581ad4, 0x582eec, 0x582dd0, 0x582418, 0x582484, 0x582294, 0x580af8, 0x580b40, 0x580dfc}; // by CityText
        return ptr<char>(ref<addr>(kTexts[size_t(t)]));
    }
    const char* name_of(sim::Role r) override { return ptr<char>(call(0x48d110, {uint32_t(r)})); }
    void go_to(sim::Person& p, sim::Errand e, sim::Building* b) override { thiscall(0x507e20, at(p), {uint32_t(e), at(b)}); }
    void appear_at(sim::Person& p, sim::Building& b) override { thiscall(0x50e730, at(p), {at(b), 0}); }
    void put_at(sim::Person& p, int32_t x, int32_t y) override { thiscall(0x505eb0, at(p), {0, uint32_t(x), uint32_t(y)}); }
    void put_at(sim::Person& p, sim::Node& n) override { thiscall(0x505e60, at(p), {1, at(n)}); }
    void set_state(sim::Person& p, sim::State s) override { thiscall(0x50e890, at(p), {uint32_t(s)}); }
    void set_job(sim::Person& p, int32_t job) override { thiscall(0x50e850, at(p), {uint32_t(job)}); }
    void set_motion(sim::Person& p, int32_t motion) override { thiscall(0x509060, at(p), {uint32_t(motion)}); }
    void stop_motion(sim::Person& p) override { thiscall(0x5090e0, at(p)); }
    bool is_walking(sim::Person& p) override { return thiscall(0x50e7a0, at(p)); }
    void walk_about(sim::Person& p) override { thiscall(0x507c90, at(p)); }
    bool pay_exterminator(sim::Restaurant& r, float amount, bool only_if_solvent) override { return uint8_t(thiscall(0x477e40, at(r), {5, bits(amount), only_if_solvent, kAll})); }
} g_city;

sim::City& city(const Call& c) { return ref<sim::City>(c.r.ecx); }
sim::Car& car(const Call& c) { return ref<sim::Car>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    {0x4d31f0, "create car", {0x56, 0x8b, 0xf1, 0x8b, 0x4c}, [](Call& c) { car(c).create(*sim::game().city(int32_t(c.args[0]))); c.r.eax = c.r.ecx; }, 4, true},
    {0x4d3260, "create saved car", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { FileReader r(c.args[0]); car(c).load(r); c.r.eax = c.r.ecx; }, 4, true},
    native<&sim::Car::destroy>(0x4d3280, "destroy car", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    {0x4d3490, "save car", {0x51, 0x56, 0x8b, 0xf1, 0x8b}, [](Call& c) { FileWriter w(c.args[0]); car(c).save(w); }, 4, true},
    native<&sim::Car::moves>(0x4d3530, "car moves", {0x8b, 0x49, 0x08, 0x85, 0xc9}, false),
    native<&sim::Car::put_at>(0x4d3560, "put car", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Car::drive>(0x4d35a0, "drive car", {0x8b, 0x44, 0x24, 0x08, 0x56}),
    native<&sim::Car::drive_somewhere>(0x4d35e0, "drive car somewhere", {0x56, 0x8b, 0xf1, 0x57, 0x6a}),
    native<&sim::Car::forget_picture>(0x4d3600, "forget picture of car", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Car::move_somewhere>(0x4d3680, "move car somewhere", {0x56, 0x57, 0x8b, 0xf1, 0xe8}),
    {0x4d44e0, "create city", {0x6a, 0xff, 0x68, 0xfe, 0x8d}, [](Call& c) { city(c).create(ptr<char>(c.args[0])); c.r.eax = c.r.ecx; }, 8, true},
    native<&sim::City::populate>(0x4d4a20, "populate city", {0x6a, 0xff, 0x68, 0x04, 0x8f}),
    {0x4d50a0, "person for restaurant", {0x6a, 0xff, 0x68, 0x1b, 0x8f}, [](Call& c) { c.r.eax = to_guest(city(c).send_to(ref<sim::Restaurant>(c.args[1]), sim::Role(c.args[0]))); }, 8, true},
    {0x4d5160, "explosion", {0x6a, 0xff, 0x68, 0x3b, 0x8f}, [](Call& c) { c.r.eax = to_guest(city(c).start_explosion(int32_t(c.args[0]), ref<sim::Building>(c.args[2]))); }, 12, true},
    native<&sim::City::send_exterminator>(0x4d5250, "exterminator", {0x6a, 0xff, 0x68, 0x5b, 0x8f}),
    native<&sim::City::send_cleaner>(0x4d5360, "cleaner", {0x6a, 0xff, 0x68, 0x7b, 0x8f}),
    native<&sim::City::send_flyer_boy>(0x4d54a0, "flyer boy", {0x6a, 0xff, 0x68, 0x9b, 0x8f}),
    native<&sim::City::call_flyer_boy_home>(0x4d5580, "flyer boy goes home", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::City::create_buildings>(0x4d5650, "create buildings", {0x6a, 0xff, 0x68, 0xbb, 0x8f}),
};
} // namespace
std::span<const Replacement> city_functions() { return kFunctions; }
void set_city_ports() {
    sim::set_city_ports(g_city);
}
} // namespace pc2::port
