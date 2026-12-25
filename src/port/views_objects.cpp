// What the pages about competitors, people, buildings and furniture do.
#include <vector>
#include "port/guest_io.h"
#include "port/port.h"
#include "port/views.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/object_windows.h"
#include "sim/person.h"
#include "sim/portraits.h"
#include "sim/restaurant.h"
#include "sim/sprite_library.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kState = 0x57d6b0, kBranchLines = 0x56aa68, kFurnitureRange = 0x56adec, kSpriteLibrary = 0x57c5cc, kPortraits = 0x57c5ec;
addr at(const void* p) { return to_guest(p); }

struct Ports final : ObjectWindowPorts {
    uint32_t function(End e) override {
        switch (e) {
        case End::RivalScreen: return 0x4ba090;
        case End::Branch: return 0x4bbfb0;
        case End::Deliveries: return 0x4c1a40;
        case End::Furniture: return 0x4c2ba0;
        case End::Oven: return 0x4c32f0;
        case End::Guest: return 0x4c58d0;
        }
        return 0;
    }
    ObjectWindows& state() override { return ref<ObjectWindows>(kState); }
    int32_t* branch_lines() override { return ptr<int32_t>(kBranchLines); }
    int32_t& furniture_range() override { return ref<int32_t>(kFurnitureRange); }
    Portraits& portraits() override { return ref<Portraits>(ref<addr>(kPortraits)); }
    SpriteLibrary& pictures() override { return ref<SpriteLibrary>(ref<addr>(kSpriteLibrary)); }

    void show_annoyances(gui::Window& w) override { call(0x4b5ac0, {at(&w)}); }
    void on_right_click(gui::Window& w, int32_t id, gui::Note note, uint32_t value) override { thiscall(0x4894d0, game_at(), {at(&w), uint32_t(id), uint32_t(note), value}); }
    void on_employee_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) override { call(0x4936a0, {at(&w), uint32_t(id), uint32_t(note), value}); }
    void mark_rival_tab(gui::Window* tabs) override { call(0x4cfa20, {at(tabs)}); }
    void show_clock(gui::Window& w) override { thiscall(0x488a10, game_at(), {at(&w)}); }
    void show_room(Restaurant& r) override { thiscall(0x488de0, game_at(), {at(&r)}); }
    List* rival_restaurants() override { return ptr<List>(thiscall(0x489880, game_at())); }
    bool contest_runs() override { return uint8_t(thiscall(0x48e060, game_at())) != 0; }
    void show_use_of_capacity(gui::Window& w, int32_t canvas, gui::Font& f, Restaurant& r, const int32_t* lines) override { call(0x4919f0, {at(&w), uint32_t(canvas), at(&f), at(&r), at(lines)}); }
    void show_lost_guests(gui::Window& w, int32_t canvas, int32_t company, Restaurant* r) override { call(0x491c80, {at(&w), uint32_t(canvas), uint32_t(company), at(r)}); }
    void show_place(gui::Window& w, int32_t canvas) override { call(0x4a53e0, {at(&w), uint32_t(canvas)}); }
    void show_talent(gui::Window& w, int32_t id, int32_t value) override { call(0x4a6680, {at(&w), uint32_t(id), uint32_t(value)}); }
    void sort_names(int32_t* ingredients, int32_t* styles) override { call(0x4a8030, {at(ingredients), at(styles)}); }
    bool is_in_use(Restaurant& r, Furniture& f) override { return call(0x489ea0, {at(&r), at(&f)}) != 0; }
    Person* unemployed_before(Person& p) override { return ptr<Person>(thiscall(0x48a2d0, game_at(), {at(&p)})); }
    Person* unemployed_after(Person& p) override { return ptr<Person>(thiscall(0x48a3b0, game_at(), {at(&p)})); }
    void show_people(gui::Window& w, int32_t place, const int32_t (&counts)[36]) override { show_counts(0x48a970, w, place, counts, sizeof counts); }
    void show_plans(gui::Window& w, int32_t place, const int32_t (&counts)[8][8]) override { show_counts(0x48ac00, w, place, counts, sizeof counts); }
    void show_guests(gui::Window& w, int32_t place, const int32_t (&counts)[8]) override { show_counts(0x48aef0, w, place, counts, sizeof counts); }
    void count_plans(Building& b, int32_t (&counts)[8][8]) override {
        const StackMemory m(sizeof counts);
        thiscall(0x48cdd0, game_at(), {at(&b), m.at()});
        std::memcpy(counts, ptr<void>(m.at()), sizeof counts);
    }
    Person* free_official(int32_t office) override { return ptr<Person>(thiscall(0x48b960, game_at(), {uint32_t(office)})); }
    void call_back(Building* from, Person* except) override { call(0x48c220, {at(from), 0, at(except)}); }
private:
    static addr game_at() { return ref<addr>(kGame); }
    static void show_counts(addr function, gui::Window& w, int32_t place, const void* counts, uint32_t bytes) {
        const StackMemory m(bytes);
        std::memcpy(ptr<void>(m.at()), counts, bytes);
        call(function, {at(&w), uint32_t(place), m.at()});
    }
} g_ports;

template <void (*Fn)(Reader&)> Replacement loads(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileReader r(c.args[0]); Fn(r); }, 0, true};
}
template <void (*Fn)(Writer&)> Replacement saves(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileWriter w(c.args[0]); Fn(w); }, 0, true};
}
const std::vector<Replacement>& functions() {
    static const std::vector<Replacement> all{
        // What fills them, and what is called when they end
        plain<show_rival_attacks>(0x4b7a00, "show rival attacks", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_furnishing>(0x4b81e0, "show rival furnishing", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_information>(0x4b83f0, "show rival information", {0xa1, 0x4c, 0x2e, 0x58, 0x00}),
        plain<show_rival_manager>(0x4b8870, "show rival manager", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_staff>(0x4b8da0, "show rival staff", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_menu>(0x4b9a40, "show rival menu", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_contest>(0x4b9c90, "show rival contest", {0x83, 0xec, 0x44, 0x8b, 0x0d}),
        plain<open_rival_screen>(0x4ba0d0, "open rival screen", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_official>(0x4bade0, "show official", {0x83, 0xec, 0x0c, 0xa1, 0xe8}),
        plain<show_mayor>(0x4bb120, "show mayor", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_rival_branch>(0x4bb650, "show rival branch", {0x8b, 0x44, 0x24, 0x04, 0x6a}),
        plain<show_criminal>(0x4bb760, "show criminal", {0x81, 0xec, 0x88, 0x00, 0x00}),
        plain<show_branch>(0x4bbfd0, "show branch", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_rival_employee>(0x4bc530, "show rival employee", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_unemployed_guard>(0x4bd340, "show unemployed guard", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        plain<show_rival_headquarters>(0x4bd750, "show rival headquarters", {0x83, 0xec, 0x1c, 0x8b, 0x0d}),
        plain<show_rival_warehouse>(0x4be490, "show rival warehouse", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_rival_guard>(0x4be820, "show rival guard", {0x8a, 0x44, 0x24, 0x08, 0x81}),
        plain<show_own_criminal>(0x4befd0, "show own criminal", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_public_building>(0x4bf4d0, "show public building", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_hired_criminals>(0x4bf730, "show hired criminals", {0x83, 0xec, 0x08, 0xa1, 0x70}),
        plain<show_hiring>(0x4bf980, "show hiring", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_building_site>(0x4c03c0, "show building site", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<show_stock>(0x4c0b30, "show stock", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_warehouse>(0x4c0ff0, "show warehouse", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_warehouse_expansion>(0x4c16e0, "show warehouse expansion", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_deliveries>(0x4c2000, "show deliveries", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_supplier>(0x4c2950, "show supplier", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_furniture>(0x4c3070, "show furniture", {0xa1, 0xe0, 0xc5, 0x57, 0x00}),
        plain<show_oven>(0x4c3610, "show oven", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_poster_advertising>(0x4c3a40, "show poster advertising", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<show_rival_poster>(0x4c47d0, "show rival poster", {0x83, 0xec, 0x20, 0x53, 0x55}),
        plain<show_police_station>(0x4c4e30, "show police station", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_stadium>(0x4c51b0, "show stadium", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_pests>(0x4c5280, "show pests", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_own_guard>(0x4c54d0, "show own guard", {0x83, 0xec, 0x08, 0xa1, 0x70}),
        plain<show_guest>(0x4c5a60, "show guest", {0x81, 0xec, 0x08, 0x01, 0x00}),
        plain<end_rival_screen>(0x4ba090, "end rival screen", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        plain<end_branch>(0x4bbfb0, "end branch", {0xa1, 0xf8, 0xd6, 0x57, 0x00}),
        plain<end_deliveries>(0x4c1a40, "end deliveries", {0xa1, 0x2c, 0xd7, 0x57, 0x00}),
        plain<end_furniture>(0x4c2ba0, "end furniture", {0xa1, 0xe0, 0xc5, 0x57, 0x00}),
        plain<end_oven>(0x4c32f0, "end oven", {0x8b, 0x0d, 0x3c, 0xd7, 0x57}),
        plain<end_guest>(0x4c58d0, "end guest", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_building_picture>(0x4bf120, "show picture of a building", {0x8b, 0x4c, 0x24, 0x18, 0x81}),
        plain<take_up_furniture>(0x4c2ed0, "take up furniture", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<sell_shown_furniture>(0x4c3000, "sell shown furniture", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        loads<load_chosen_supplier>(0x4c0d40, "load chosen supplier", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_chosen_supplier>(0x4c0d60, "save chosen supplier", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        // What happens in them
        events<on_rival_annoyances_event>(Window::RivalAnnoyances, "events: rival annoyances", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_rival_attacks_event>(Window::RivalAttacks, "events: rival attacks", {0x8b, 0x44, 0x24, 0x0c, 0x55}),
        events<on_rival_furnishing_event>(Window::RivalFurnishing, "events: rival furnishing", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_rival_information_event>(Window::RivalInformation, "events: rival information", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_rival_manager_event>(Window::RivalManager, "events: rival manager", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_rival_staff_event>(Window::RivalStaff, "events: rival staff", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_rival_menu_event>(Window::RivalMenu, "events: rival menu", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_rival_contest_event>(Window::RivalContest, "events: rival contest", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_rival_screen_event>(Window::RivalScreen, "events: rival screen", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_official_event>(Window::CivilServant, "events: official", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_mayor_event>(Window::Mayor, "events: mayor", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_rival_branch_event>(Window::SelectedRivalBranch, "events: rival branch", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_criminal_event>(Window::SelectedCriminal, "events: criminal", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_branch_event>(Window::SelectedBranch, "events: branch", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_rival_employee_event>(Window::SelectedRivalEmployee, "events: rival employee", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_unemployed_guard_event>(Window::SelectedJobSeekingGuard, "events: unemployed guard", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_rival_headquarters_event>(Window::SelectedRivalHeadquarters, "events: rival headquarters", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_rival_warehouse_event>(Window::SelectedRivalWarehouse, "events: rival warehouse", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_rival_guard_event>(Window::SelectedRivalGuard, "events: rival guard", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_own_criminal_event>(Window::SelectedOwnCriminal, "events: own criminal", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_assign_criminals_event>(Window::AssignCriminals, "events: assign criminals", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_public_building_event>(Window::SelectedPublicBuilding, "events: public building", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_hiring_event>(Window::HireCriminals, "events: hiring", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_building_site_event>(Window::UnderConstruction, "events: building site", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_stock_event>(Window::WarehouseStock, "events: stock", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_warehouse_event>(Window::WarehouseInformation, "events: warehouse", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_warehouse_expansion_event>(Window::WarehouseExpansion, "events: warehouse expansion", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_deliveries_event>(Window::WarehouseDeliveries, "events: deliveries", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_supplier_event>(Window::WarehouseSupplier, "events: supplier", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_furniture_event>(Window::SelectedFurniture, "events: furniture", {0x51, 0x8b, 0x44, 0x24, 0x10}),
        events<on_oven_event>(Window::SelectedOven, "events: oven", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_selected_employee_event>(Window::SelectedEmployee, "events: selected employee", {0x8b, 0x44, 0x24, 0x10, 0x8b}),
        events<on_poster_event>(Window::PosterAdvertising, "events: poster", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_rival_poster_event>(Window::RivalPosterAdvertising, "events: rival poster", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_police_station_event>(Window::PoliceStation, "events: police station", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_stadium_event>(Window::Stadium, "events: stadium", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_pests_event>(Window::Pests, "events: pests", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_own_guard_event>(Window::SelectedOwnGuard, "events: own guard", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_guest_event>(Window::SelectedGuest, "events: guest", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
    };
    return all;
}
} // namespace

std::span<const Replacement> object_view_functions() { return functions(); }
void connect_object_views() { set_object_window_ports(g_ports); }
void install_object_views() { install(functions()); }
} // namespace pc2::port
