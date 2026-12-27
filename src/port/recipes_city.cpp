// The beginning of a city, its people and its cars.
#include "port/guest_io.h"
#include "port/recipes.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/restaurant.h"

namespace pc2::port {
using namespace guest;
namespace {
sim::City& city(const Call& c) { return ref<sim::City>(c.r.ecx); }
sim::Car& car(const Call& c) { return ref<sim::Car>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    {0x482740, "add city to the game", {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) {
        sim::add_city(ref<sim::Game>(c.r.ecx), ref<sim::City>(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2]));
    }, 12, true},
    {0x4d31f0, "create car", {0x56, 0x8b, 0xf1, 0x8b, 0x4c}, [](Call& c) { car(c).create(*sim::game().city(int32_t(c.args[0]))); c.r.eax = c.r.ecx; }, 4, true},
    {0x4d3260, "create saved car",     {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { FileReader r(c.args[0]); car(c).load(r); c.r.eax = c.r.ecx; }, 4, true},
    native<&sim::Car::destroy>(0x4d3280, "destroy car", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    {0x4d3490, "save car", {0x51, 0x56, 0x8b, 0xf1, 0x8b}, [](Call& c) { FileWriter w(c.args[0]); car(c).save(w); }, 4, true},
    native<&sim::Car::moves>          (0x4d3530, "car moves",             {0x8b, 0x49, 0x08, 0x85, 0xc9}, false),
    native<&sim::Car::put_at>         (0x4d3560, "put car",               {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Car::drive>          (0x4d35a0, "drive car",             {0x8b, 0x44, 0x24, 0x08, 0x56}),
    native<&sim::Car::drive_somewhere>(0x4d35e0, "drive car somewhere",   {0x56, 0x8b, 0xf1, 0x57, 0x6a}),
    native<&sim::Car::forget_picture> (0x4d3600, "forget picture of car", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::Car::move_somewhere> (0x4d3680, "move car somewhere",    {0x56, 0x57, 0x8b, 0xf1, 0xe8}),
    {0x4d44e0, "create city", {0x6a, 0xff, 0x68, 0xfe, 0x8d}, [](Call& c) { city(c).create(ptr<char>(c.args[0])); c.r.eax = c.r.ecx; }, 8, true},
    native<&sim::City::populate>(0x4d4a20, "populate city", {0x6a, 0xff, 0x68, 0x04, 0x8f}),
    {0x4d50a0, "person for restaurant", {0x6a, 0xff, 0x68, 0x1b, 0x8f}, [](Call& c) {
        c.r.eax = to_guest(city(c).send_to(ref<sim::Restaurant>(c.args[1]), sim::Role(c.args[0])));
    }, 8, true},
    {0x4d5160, "explosion", {0x6a, 0xff, 0x68, 0x3b, 0x8f}, [](Call& c) {
        c.r.eax = to_guest(city(c).start_explosion(int32_t(c.args[0]), ref<sim::Building>(c.args[2])));
    }, 12, true},
    native<&sim::City::send_exterminator>  (0x4d5250, "exterminator",        {0x6a, 0xff, 0x68, 0x5b, 0x8f}),
    native<&sim::City::send_cleaner>       (0x4d5360, "cleaner",             {0x6a, 0xff, 0x68, 0x7b, 0x8f}),
    native<&sim::City::send_flyer_boy>     (0x4d54a0, "flyer boy",           {0x6a, 0xff, 0x68, 0x9b, 0x8f}),
    native<&sim::City::call_flyer_boy_home>(0x4d5580, "flyer boy goes home", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::City::create_buildings>   (0x4d5650, "create buildings",    {0x6a, 0xff, 0x68, 0xbb, 0x8f}),
};
} // namespace
std::span<const Replacement> city_functions() { return kFunctions; }
} // namespace pc2::port
