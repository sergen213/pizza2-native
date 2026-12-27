// The screens of a city: symbols on its small map, clicks, steps of its people, and the rows of tabs.
#include "port/city_screen.h"
#include "port/port.h"
#include "sim/city.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/movement.h"
#include "sim/tabs.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kClickTarget = 0x57dfb0;

sim::City& city(const Call& c) { return ref<sim::City>(c.r.ecx); }
sim::Point point(const uint32_t* a) { return {int32_t(a[0]), int32_t(a[1])}; }
template <void (*Fn)(sim::gui::Window&, int32_t, sim::gui::Note, uint32_t)> void event(Call& c) {
    Fn(ref<sim::gui::Window>(c.args[0]), int32_t(c.args[1]), sim::gui::Note(c.args[2]), c.args[3]);
}
void furniture_worth(Call& c) {
    const auto w = ref<sim::Furniture>(c.r.ecx).worth(ref<sim::Player>(c.args[0]));
    if (c.args[1]) ref<int32_t>(c.args[1]) = w.value;
    c.r.eax = uint32_t(w.repair);
}
constexpr std::array<uint8_t, 5> kLoadsNote{0x8b, 0x44, 0x24, 0x0c, 0x48};
constexpr Replacement kFunctions[] = {
    native<&sim::Building::show_on_small_map>    (0x4d2600, "show building on small map",     {0x81, 0xec, 0x30, 0x01, 0x00}),
    native<&sim::Building::remove_from_small_map>(0x4d28b0, "remove building from small map", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
    native<&sim::City::load_small_picture>       (0x4d4880, "load small picture of city",     {0x6a, 0xff, 0x68, 0x4e, 0x8e}),
    {0x4d6570, "clicked people",    {0x83, 0xec, 0x1c, 0xa1, 0x70}, [](Call& c) { city(c).people_at(ref<sim::List>(c.args[0]), point(c.args + 1)); }, 12, true},
    {0x4d64b0, "clicked buildings", {0x51, 0x53, 0x55, 0x8b, 0x6c}, [](Call& c) {
        city(c).buildings_at(ref<sim::List>(c.args[0]), point(c.args + 1));
    }, 12, true},
    {0x4d6770, "click target",      {0x6a, 0xff, 0x68, 0x5b, 0x90}, [](Call& c) {
        const sim::ClickTarget t = city(c).target_at(point(c.args));
        auto& result = ref<sim::ClickTarget>(kClickTarget);
        result.kind = t.kind;
        result.object = t.object;
        c.r.eax = kClickTarget;
    }, 8, true},
    {0x40b900, "step of all people", {0x83, 0xec, 0x10, 0x53, 0x55}, [](Call& c) { sim::move_people(ref<sim::Game>(c.r.ecx), int32_t(c.args[0])); }, 4, true},
    {0x40bab0, "step of all cars",   {0x55, 0x8b, 0xe9, 0x57, 0x33}, [](Call& c) { sim::move_cars(ref<sim::Game>(c.r.ecx)); }, 0, true},
    {0x4d14d0, "event of recipe tabs", kLoadsNote, event<sim::on_recipe_tabs_event>, 0, true},
    {0x4d1830, "event of statistics tabs", kLoadsNote, event<sim::on_statistics_tabs_event>, 0, true},
    {0x4d19d0, "event of option tabs", kLoadsNote, event<sim::on_option_tabs_event>, 0, true},
    {0x4e5f40, "worth of furniture", {0x56, 0x57, 0x8b, 0xf9, 0x6a}, furniture_worth, 8, true},
    native<&sim::Furniture::price>(0x4e63f0, "price of furniture", {0x8b, 0x49, 0x04, 0xa1, 0x70}),
    {0x4f3490, "corner of view", {0x8b, 0x4c, 0x24, 0x04, 0x8b}, [](Call& c) {
        int32_t &x = ref<int32_t>(c.args[0]), &y = ref<int32_t>(c.args[1]);
        const sim::Point corner = ref<sim::Map>(c.r.ecx).corner_of_view({x, y});
        x = corner.x;
        y = corner.y;
    }, 8, true},
    native<&sim::Map::left_corner> (0x4eda60, "left corner",  {0x56, 0x8b, 0x74, 0x24, 0x08}),
    native<&sim::Map::right_corner>(0x4edaf0, "right corner", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
};
} // namespace
std::span<const Replacement> city_screen_functions() { return kFunctions; }
void install_city_screen() { install(kFunctions); }
} // namespace pc2::port
