// What the windows of the game do: dialogs, pages and their shared parts.
#include "port/views.h"
#include <vector>
#include "port/bind.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/screen_parts.h"
#include "sim/archives.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/clock.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/map.h"
#include "sim/map_picture.h"
#include "sim/map_view.h"
#include "sim/messages.h"
#include "sim/placing.h"
#include "sim/restaurant.h"
#include "sim/settings.h"
#include "sim/sound.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kMenu = 0x57c5e0, kSound = 0x57ba0c, kArchives = 0x57c5d8, kTexts = 0x580ad0, kDisplay = 0x57c5c8, kUnknownRole = 0x568310, kRestaurantEnds = 0x48e670;
addr at(const void* p) { return to_guest(p); }
Game& self(const Call& c) { return ref<Game>(c.r.ecx); }

addr context_of(gui::Canvas& c) { return thiscall(0x521b10, at(&c)); }
struct Ports final : WindowPorts {
    gui::MenuSystem& menu() override { return ref<gui::MenuSystem>(ref<addr>(kMenu)); }
    Sound& sound() override { return ref<Sound>(ref<addr>(kSound)); }
    Archives& archives() override { return ref<Archives>(ref<addr>(kArchives)); }
    gui::Window* open(Window w, uint32_t& number) override { return ptr<gui::Window>(build_window(w, number)); }
    void remove(Object* o) override { thiscall(ref<addr>(o->vtable()), at(o), {1}); }

    void fill(Window w, gui::Window& window) override {
        const addr to = at(&window);
        switch (w) {
        case Window::BranchInformation: call(0x491ea0, {to}); break;
        case Window::BranchStaff: call(0x493110, {to, 0, 0}); break;
        case Window::BranchFurnishing: call(0x490b00, {to}); break;
        case Window::BranchMenu: call(0x4962e0, {to, 1}); break;
        case Window::BranchBalance: call(0x48fad0, {to}); break;
        case Window::BranchAdvertising: call(0x497180, {to}); break;
        case Window::BranchDecorator: call(0x492440, {to}); break;
        case Window::BranchManager: call(0x492b20, {to}); break;
        case Window::BranchExpansion: fill_extension_page(window); break;
        case Window::UnderConstruction: call(0x4c03c0, {to}); break;
        case Window::HireStaff: call(0x4951f0, {to, 0}); break;
        case Window::TownInformation: call(0x4a6c20, {to}); break;
        case Window::TownCharacters: call(0x4a6990, {to}); break;
        case Window::ConstructBuilding: call(0x4a5420, {to}); break;
        case Window::RentBuilding: call(0x4a7180, {to, 1}); break;
        case Window::TownAims: call(0x4a7c30, {to, 1}); break;
        case Window::TownBalance: call(0x4a5bb0, {to}); break;
        case Window::TownAdvertising: call(0x4a81f0, {to}); break;
        case Window::WarehouseDeliveries: call(0x4c2000, {to}); break;
        case Window::WarehouseExpansion: call(0x4c16e0, {to}); break;
        case Window::RivalInformation: call(0x4b83f0, {to, 0}); break;
        case Window::RivalStaff: call(0x4b8da0, {to}); break;
        case Window::RivalFurnishing: call(0x4b81e0, {to}); break;
        case Window::RivalMenu: call(0x4b9a40, {to}); break;
        case Window::RivalContest: call(0x4b9c90, {to}); break;
        case Window::RivalAnnoyances: call(0x4b63f0, {to}); break;
        case Window::RivalAttacks: call(0x4b7a00, {to}); break;
        case Window::RivalManager: call(0x4b8870, {to}); break;
        case Window::Syndicate: call(0x4a36d0, {to}); break;
        case Window::HeadquartersGuards: call(0x4a48b0, {to}); break;
        case Window::HeadquartersExpansion: call(0x4a2a10, {to}); break;
        case Window::HeadquartersInformation: call(0x4a3f70, {to}); break;
        case Window::TownPolice: call(0x4aa690, {to}); break;
        case Window::TownAdministration: call(0x4aa340, {to}); break;
        case Window::RecipeBook: call(0x4983f0, {to}); break;
        case Window::CreateRecipe: call(0x4999f0, {to, 1}); break;
        case Window::ContestIngredients: call(0x49e940, {to}); break;
        case Window::MenuCard: call(0x49bd90, {to, 1}); break;
        case Window::AutomaticRecipes: call(0x49af20, {to}); break;
        case Window::ContestTask: call(0x49cf90, {to}); break;
        case Window::CreateContestRecipe: call(0x49d770, {to}); break;
        case Window::RecipeIngredients: call(0x49e270, {to}); break;
        case Window::StatisticsBranches: call(0x4ad9a0, {to, 1}); break;
        case Window::StatisticsStaff: call(0x4b2240, {to}); break;
        case Window::StatisticsRecipes: call(0x4b3fb0, {to, 1}); break;
        case Window::StatisticsBalance: call(0x4ab970, {to}); break;
        case Window::StatisticsCompanies: call(0x4b0090, {to}); break;
        case Window::GlossaryPersons: call(0x4afd10, {to}); break;
        case Window::GlossaryHouses: call(0x4aef90, {to}); break;
        case Window::GlossaryBuildings: call(0x4aeac0, {to}); break;
        case Window::GlossaryIcons: call(0x4af370, {to}); break;
        case Window::LoadGame: call(0x4a0a70, {to}); break;
        case Window::SaveGame: call(0x4a1b00, {to}); break;
        case Window::SoundOptions: call(0x4a1170, {to}); break;
        case Window::SelectedCriminal: call(0x4bb760, {to}); break;
        case Window::WarehouseInformation: call(0x4c0ff0, {to}); break;
        case Window::SelectedRivalWarehouse: call(0x4be490, {to}); break;
        case Window::SelectedRivalHeadquarters: call(0x4bd750, {to}); break;
        case Window::Mayor: call(0x4bb120, {to, 1}); break;
        case Window::HireCriminals: call(0x4bf980, {to}); break;
        case Window::PosterAdvertising: call(0x4c3a40, {to}); break;
        case Window::Stadium: call(0x4c51b0, {to}); break;
        case Window::WarehouseSupplier: call(0x4c2950, {to}); break;
        case Window::SelectedFurniture: call(0x4c3070, {to}); break;
        case Window::SelectedJobSeekingGuard: call(0x4bd340, {to}); break;
        case Window::SelectedRivalGuard: call(0x4be820, {to, 1}); break;
        case Window::SelectedGuest: call(0x4c5a60, {to}); break;
        case Window::CivilServant: call(0x4bade0, {to, 1}); break;
        case Window::SelectedOwnCriminal: call(0x4befd0, {to}); break;
        case Window::SelectedPublicBuilding: call(0x4bf4d0, {to}); break;
        case Window::SelectedOwnGuard: call(0x4c54d0, {to}); break;
        case Window::SelectedRivalBranch: call(0x4bb650, {to}); break;
        case Window::WarehouseStock: call(0x4c0b30, {to}); break;
        case Window::SelectedRivalEmployee: call(0x4bc530, {to, 1}); break;
        case Window::Pests: call(0x4c5280, {to}); break;
        case Window::RivalPosterAdvertising: call(0x4c47d0, {to}); break;
        case Window::SelectedBranch: call(0x4bbfd0, {to}); break;
        case Window::PoliceStation: call(0x4c4e30, {to}); break;
        case Window::SelectedEmployee: call(0x493110, {to, 1, 1}); break;
        case Window::ComputerPlayerStatus: call(0x4c5fc0, {to}); break;
        case Window::TownScreen: call(0x4a90a0, {to}); break;
        case Window::RivalScreen: call(0x4ba0d0, {to}); break;
        case Window::BranchScreen: fill_restaurant_window(window); break;
        case Window::PizzaEditor: call(0x49f6e0, {to}); break;
        case Window::StatisticsScreen: call(0x4b5110, {to}); break;
        case Window::HeadquartersScreen: call(0x4a24a0, {to}); break;
        case Window::ResultPoints: call(0x4ca880, {to}); break;
        case Window::ResultCurves: call(0x4c86f0, {to}); break;
        case Window::MissionFailed: call(0x4ce720, {to}); break;
        case Window::MissionBriefing: call(0x4cdac0, {to}); break;
        case Window::LoadGameScreen: call(0x4ce450, {to}); break;
        case Window::SelectedOven: call(0x4c3610, {to}); break;
        default: break;                                     // nothing to fill, as in the options of the pictures and of the game
        }
    }
    void mark_tab(int32_t view, gui::Window* tabs) override {
        constexpr addr kMarks[] = {0x4cec60, 0x4cefe0, 0x4cf380, 0x4cf690, 0x4cfc80, 0x4d0040, 0x4d01c0};  // by view, from 1
        call(kMarks[view - 1], {at(tabs)});
    }
    void mark_rival_tabs(gui::Window* tabs) override { call(0x4cfa20, {at(tabs)}); }
    void wait_in_failed_mission() override {
        constexpr addr kIsOpen = 0x56b40c, kSleep = 0x55c08c, kWaitForSingleObject = 0x55c090, kProgramEnds = 0x57c0d8;
        while (ref<int32_t>(kIsOpen)) {
            thiscall(0x525a10, ref<addr>(kMenu), {0});
            call(ref<addr>(kSleep), {1});
            if (!call(ref<addr>(kWaitForSingleObject), {ref<uint32_t>(kProgramEnds), 0})) return;
        }
    }
    bool campaign_is_won() override { return ref<int32_t>(0x57c5c0) == 2 && ref<int32_t>(0x57bb40) > 9; }
    void play_ending() override {
        constexpr uint32_t kToMainMenu = 0x15;
        for (const char* const film : {"won_s.bik", "credits_s.bik"}) call(0x4ce9d0, {0, at(std::strcpy(&scratch<char>(), film))});
        ref<uint32_t>(0x56386c) = kToMainMenu;
    }

    void fill_subject(Window w, gui::Window& window) override {
        if (w == Window::HireStaff) call(0x4951f0, {at(&window), 1});
        else fill(w, window);
    }
    void take_away_placed_furniture(Map& m) override { thiscall(0x4f58e0, at(&m)); }
    int32_t furniture_button() override { return ref<int32_t>(0x568404); }

    int32_t& asked_letter() override { return ref<int32_t>(0x567da0); }
    uint32_t restaurant_end_function() override { return kRestaurantEnds; }
    void show_inside(Restaurant& r) override { thiscall(0x488de0, at(&game()), {at(&r)}); }
    uint32_t menu_failure_handler() override { return 0x4c63f0; }
    void follow(Person& p) override { thiscall(0x508070, at(&p)); }
    void visit(Building& b, bool v) override { call(0x4a9320, {at(&b), v}); }
    FurnitureTool furniture_tool() override { return FurnitureTool(ref<int32_t>(0x56adec)); }
    void move_furniture(Furniture& f) override { call(0x4c2ed0, {at(&f)}); }
    void sell_furniture(Furniture& f) override { call(0x4c3000, {at(&f)}); }
    sim::Ptr<gui::Window>& map_window() override { return ref<sim::Ptr<gui::Window>>(0x57c674); }
    Size screen() override { return {ref<int32_t>(0x571958), ref<int32_t>(0x57195c)}; }
    void add_map_canvas(gui::Window& w) override { thiscall(0x4859c0, at(&game()), {at(&w)}); }
    void create_map_view(gui::Canvas* canvas, int32_t height) override {
        ref<int32_t>(0x580a50) = height;
        const Size view{screen().width << height, screen().height << height};
        ref<Size>(0x571950) = view;
        thiscall(0x4ea230, ref<addr>(0x57c5cc), {ref<addr>(kDisplay), uint32_t(view.width), uint32_t(view.height), canvas ? context_of(*canvas) : 0, 0, 0});
    }
    int32_t zoom() override { return ref<int32_t>(0x580a50); }
    void draw_map(Map& m, const Rect& view) override {
        const StackMemory area(sizeof view);
        ref<Rect>(area.at()) = view;
        thiscall(0x4ef9e0, at(&m), {0, 0, 0, area.at()});   // the first three were for a window of Windows; src/mirror has a hook here
    }
    void draw_building_site(Object& picture, gui::Canvas& canvas) override { port::draw_building_site(at(&picture), context_of(canvas)); }
    Object* load_picture(const char* file) override {
        const StackMemory memory(260);
        auto* const failed = ptr<uint32_t>(memory.at());
        char* const name = ptr<char>(memory.at() + 4);
        std::snprintf(name, 256, "%s", file);
        *failed = 0;
        auto* const picture = ptr<Object>(thiscall(0x535fc0, call(0x54e221, {0x11c}), {at(name), ref<addr>(kDisplay), ref<addr>(kArchives), at(failed), 0}));
        if (!*failed) return picture;
        remove(picture);
        return nullptr;
    }
    void forget_figures() override { thiscall(0x4e9d90, ref<addr>(0x57c5cc)); }
    void set_view_limits(Map& m) override { thiscall(0x4ed0a0, at(&m)); }
    void set_height(int32_t h) override { thiscall(0x485a80, at(&game()), {uint32_t(h)}); }
    float& least_daylight() override { return ref<float>(0x57ba00); }
    int32_t& light() override { return ref<int32_t>(0x585518); }
    void draw_small_picture(gui::Canvas& canvas, Object* picture) override {
        if (picture) {
            thiscall(0x53d570, at(picture), {context_of(canvas), 0, 0});
            return;
        }
        const StackMemory area(sizeof(Rect));
        ref<Rect>(area.at()) = {0, 0, 128, 128};
        thiscall(0x5395a0, context_of(canvas), {area.at(), 0, 1});
    }
    void draw_disc(gui::Canvas& canvas, int32_t x, int32_t y, int32_t radius, uint32_t colour) override {
        call(0x53e5a0, {context_of(canvas), uint32_t(x), uint32_t(y), uint32_t(radius), thiscall(0x539840, context_of(canvas), {colour}) & 0xffff});
    }
    Point position_of(Person& p) override {
        const StackMemory place(8);
        ref<Point>(place.at()) = {};
        thiscall(0x505ef0, at(&p), {0, place.at(), place.at() + 4});
        return ref<Point>(place.at());
    }
    AutomaticSaves& automatic_saves() override { return ref<AutomaticSaves>(0x57b9f0); }
    Size map_view() override { return {ref<int32_t>(0x571950), ref<int32_t>(0x571954)}; }
    bool is_on_floor(Person& p) override { return uint8_t(thiscall(0x505e00, at(&p))); }
    const Cell* cell_of(Person& p) override { return ptr<Cell>(thiscall(0x509e20, at(&p))); }
    bool would_be_locked_in(Person& p, const List& cells) override { return uint8_t(thiscall(0x509cf0, at(&p), {at(&cells)})) || uint8_t(thiscall(0x509eb0, at(&p), {at(&cells)})); }
    void hide_in(Person& p, Building* b) override { thiscall(0x50ab30, at(&p), {at(b)}); }
    void avoid_obstacles(Person& p) override { thiscall(0x509c10, at(&p)); }
    void go_to(Person& p, int32_t errand, Building* b) override { thiscall(0x507e20, at(&p), {uint32_t(errand), at(b)}); }
    void set_job(Person& p, Job j) override { thiscall(0x50e850, at(&p), {uint32_t(j)}); }
    void set_bubble(Person& p, int32_t b) override { thiscall(0x507550, at(&p), {uint32_t(b)}); }
    void give_up_job(Person& p) override { thiscall(0x50bc40, at(&p)); }
    void leave_program() override { ref<int32_t>(0x57c5c0) = 1; }
    void save_options() override { call(0x406cd0); }
    bool has_saved_game() override { return call(0x4a1450); }
} g_ports;


const std::vector<Replacement>& functions() {
    static const std::vector<Replacement> all{
        // Dialogs
        method<close_dialog>(0x482890, "close dialog", {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
        method<sim::dialog_owner>(0x482910, "owner of dialog", {0x8b, 0x81, 0x70, 0x02, 0x00}),
        method<show_offer>(0x482930, "show offer of a mission", {0x81, 0xec, 0x04, 0x02, 0x00}),
        method<show_message>(0x482b70, "show message", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<ask>(0x482c40, "ask", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<show_help>(0x482d70, "show help", {0xb8, 0x04, 0x20, 0x00, 0x00}),
        method<show_tutorial>(0x482f40, "show tutorial", {0x81, 0xec, 0x04, 0x01, 0x00}),
        method<show_player_status>(0x482b30, "show status of the computer players", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<tutorial_to_front>(0x482f10, "tutorial to the front", {0x8b, 0x81, 0x6c, 0x02, 0x00}),
        method<keep_chosen_line>(0x483120, "keep chosen line", {0x56, 0x8b, 0xf1, 0x6a, 0x00}),
        method<close_tutorial>(0x4830e0, "close tutorial", {0x8b, 0x81, 0x6c, 0x02, 0x00}),
        method<set_dialog_position>(0x483110, "set position of dialog", {0x8b, 0x44, 0x24, 0x04, 0x89}),
        method<show_lines>(0x483150, "show lines of a list", {0x51, 0x56, 0x8b, 0xf1, 0xc7}),
        method<choose_from_list>(0x483210, "choose from list", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<ask_for_text>(0x4833b0, "ask for text", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<show_towns>(0x483530, "show towns", {0x56, 0x57, 0x8b, 0xf9, 0x8b}),
        method<choose_town>(0x4835c0, "choose town", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<open_letter>(0x48b9b0, "open letter", {0x8b, 0x44, 0x24, 0x04, 0x53}),
        method<show_or_hide_tutorial>(0x48cae0, "show or hide tutorial", {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
        method<show_failure>(0x48d420, "show failure", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        {0x48d4c0, "show failure in the menu", {0x51, 0x8d, 0x44, 0x24, 0x00}, [](Call& c) { show_failure_in_menu(ptr<char>(c.args[0]), ptr<char>(c.args[1])); }, 8, true},
        // Looking for a name
        method<ask_for_person>(0x48bae0, "ask for a person", {0x83, 0xec, 0x40, 0x8b, 0xd1}),
        method<search_person>(0x48bb70, "search person", {0x6a, 0xff, 0x68, 0xd6, 0x83}),
        method<show_chosen_person>(0x48bda0, "show chosen person", {0x56, 0x8b, 0xf1, 0x6a, 0x00}),
        method<show_person_or_his_place>(0x48bdd0, "show person or his place", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        {0x48a4c0, "choose place", {0x6a, 0xff, 0x68, 0xab, 0x83}, [](Call& c) { choose_place(self(c)); }, 4, true},    // it does not read the argument
        method<become_company>(0x48c160, "become another company", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        // Pages
        method<close_page>(0x482880, "close page", {0x8d, 0x81, 0x64, 0x02, 0x00}),
        method<open_restaurant_page>(0x484270, "open page of restaurant", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_town_page>(0x484650, "open page of town", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
        method<change_view>(0x4850a0, "change view", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        method<show_person>(0x48bef0, "show person", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        method<show_own_restaurant>(0x48cbb0, "show own restaurant", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
        method<stop_placing>(0x48cfa0, "stop placing furniture", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
        method<open_subject>(0x483740, "open page about something", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<close_all_windows>(0x483c40, "close all windows of a view", {0x8b, 0x44, 0x24, 0x04, 0x56}),
        method<show_subject>(0x483fd0, "show something", {0x55, 0x56, 0x57, 0x8b, 0x7c}),
        method<open_rival_page>(0x4844c0, "open page of a rival", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_headquarters_page>(0x4848b0, "open page of the headquarters", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_administration_page>(0x484a90, "open page of the administration", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_recipe_page>(0x484c50, "open page of the recipes", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_statistics_page>(0x484de0, "open page of the statistics", {0x51, 0x56, 0x57, 0x8b, 0xf9}),
        method<open_options_page>(0x484f60, "open page of the options", {0x51, 0x56, 0x8b, 0xf1, 0x57}),
        // A restaurant
        plain<fill_restaurant_window>(0x48e800, "fill window of a restaurant", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<leave_restaurant_window>(kRestaurantEnds, "end of the window of a restaurant", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        plain<fill_extension_page>(0x48f860, "fill page about extending", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        plain<show_extension>(0x48f710, "show state of the extension", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        events<on_restaurant_event>(Window::BranchScreen, "events of a restaurant", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        method<show_time>(0x488a10, "show time", {0x83, 0xec, 0x40, 0x53, 0x8b}),
        // The map
        {0x485bb0, "change to next view", {0x83, 0xec, 0x14, 0x53, 0x55}, [](Call& c) { change_to_next_view(self(c)); }, 0, true},
        method<sim::add_map_canvas>(0x4859c0, "add canvas of the map", {0x53, 0x55, 0x56, 0x8b, 0x74}),
        method<set_shown_map>(0x4858a0, "set shown map", {0x56, 0x8b, 0xf1, 0x8b, 0x8e}),
        method<set_background>(0x4858d0, "set background", {0x6a, 0xff, 0x68, 0x1b, 0x82}),
        {0x485ae0, "show map", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, [](Call& c) { show_map(self(c), ref<Map>(c.args[0]), c.args[1] == 1); }, 8, true},
        {0x488db0, "show map of the town", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, [](Call& c) { show_town_map(self(c), ref<Map>(c.args[0])); }, 4, true},
        {0x488de0, "show inside of a restaurant", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { show_inside(self(c), ref<Restaurant>(c.args[0])); }, 4, true},
        {0x48b8a0, "move view of the map", {0x51, 0x53, 0x55, 0x56, 0x8b}, [](Call& c) { move_view(self(c), ref<Map>(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2])); }, 12, true},
        {0x4894d0, "drag the map", {0x8b, 0x44, 0x24, 0x08, 0x53}, [](Call& c) { drag_map(self(c), int32_t(c.args[1]), gui::Note(c.args[2]), ref<MouseMove>(c.args[3])); }, 16, true},
        method<set_height>(0x485a80, "set height of the view", {0x8b, 0x44, 0x24, 0x04, 0x56}),
        method<greatest_height>(0x485ac0, "greatest height of the view", {0x83, 0xb9, 0x1c, 0x2e, 0x00}),
        {0x485700, "set daylight", {0x83, 0xec, 0x70, 0x53, 0x55}, [](Call& c) { set_daylight(self(c), std::bit_cast<float>(c.args[0])); c.r.eax = 1; }, 4, true},
        {0x485820, "update light", {0x56, 0x8b, 0xb1, 0x94, 0x00}, [](Call& c) { c.r.eax = update_light(self(c), ref<Map>(c.args[0])); }, 4, true},
        method<draw_small_map>(0x48b600, "draw small map", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
        method<show_small_labels>(0x48cb30, "labels of the small map", {0x53, 0x55, 0x56, 0x8b, 0xf1}),
        {0x48d2b0, "count guests near by", {0x83, 0xec, 0x10, 0x33, 0xc0}, [](Call& c) { count_guests_near(self(c), ref<Building>(c.args[0]), int32_t(c.args[1]), ref<int32_t[8]>(c.args[2])); }, 12, true},
        method<save_from_time_to_time>(0x48b570, "automatic save", {0x56, 0x8b, 0xf1, 0x57, 0x33}),
        method<stop_timers>(0x48d0c0, "stop timers", {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
        // Furniture
        {0x489180, "can furniture stand there", {0x51, 0x53, 0x55, 0x8b, 0xe9}, [](Call& c) {
            const auto a = [&c](int i) { return int32_t(c.args[i]); };
            c.r.eax = can_stand(self(c), {a(0), a(1), a(3) != 0, a(4), a(5)}, a(2) != 0);
        }, 24, true},
        {0x489c50, "is in the way", {0x83, 0xec, 0x1c, 0x8b, 0x81}, [](Call& c) { c.r.eax = is_in_the_way(self(c), ref<List>(c.args[0])); }, 4, true},
        {0x489e20, "blocks people", {0x8b, 0x81, 0x9c, 0x00, 0x00}, [](Call& c) { c.r.eax = blocks_people(self(c), ref<List>(c.args[0])); }, 4, true},
        method<turn_placed>(0x489b60, "turn furniture", {0x56, 0x8b, 0xf1, 0x6a, 0x00}),
        {0x4893a0, "press while furnishing", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { c.r.eax = press_while_furnishing(self(c), int32_t(c.args[0])); }, 8, true},   // nor the second one here
        {0x489bc0, "take furniture away", {0x8b, 0x44, 0x24, 0x04, 0x53}, [](Call& c) { c.r.eax = take_away(self(c), ref<Restaurant>(c.args[0]), ref<Furniture>(c.args[1])); }, 8, true},
        {0x489ea0, "is furniture in use", {0x53, 0x55, 0x56, 0x8b, 0x74}, [](Call& c) { c.r.eax = is_in_use(ref<Restaurant>(c.args[0]), ref<Furniture>(c.args[1])); }, 8, true},
        // Parts
        plain<show_stars>(0x48e6d0, "show stars", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_logo>(0x4a66d0, "show logo", {0x8b, 0x4c, 0x24, 0x0c, 0x81}),
        plain<show_mood>(0x4a80e0, "show mood", {0x81, 0xec, 0x00, 0x01, 0x00}),
        // Rows of figures
        {0x48a5a0, "show visits", {0x81, 0xec, 0xc8, 0x00, 0x00}, [](Call& c) { c.r.eax = show_visits(ref<gui::Window>(c.args[0]), int32_t(c.args[1]), int32_t(c.args[2]), ref<int32_t[8][8]>(c.args[3])); }, 16, true},
        {0x48a970, "show crowd", {0x83, 0xec, 0x7c, 0x55, 0x8b}, [](Call& c) { c.r.eax = show_crowd(ref<gui::Window>(c.args[0]), int32_t(c.args[1]), ref<int32_t[36]>(c.args[2])); }, 12, true},
        {0x48ac00, "show visits by hour", {0x81, 0xec, 0xb8, 0x02, 0x00}, [](Call& c) { show_visits_by_hour(ref<gui::Window>(c.args[0]), int32_t(c.args[1]), ref<int32_t[8][8]>(c.args[2])); c.r.eax = 1; }, 12, true},
        {0x48aef0, "show guests", {0x81, 0xec, 0xb0, 0x02, 0x00}, [](Call& c) { show_guests(ref<gui::Window>(c.args[0]), int32_t(c.args[1]), ref<int32_t[8]>(c.args[2])); c.r.eax = 1; }, 12, true},
        {0x48b1b0, "show guests near by", {0x81, 0xec, 0x64, 0x02, 0x00}, [](Call& c) { show_guests_near(ref<gui::Window>(c.args[0]), int32_t(c.args[1]), ref<int32_t[8]>(c.args[2])); c.r.eax = 1; }, 12, true},
        // Questions about the game
        method<company_of_player>(0x482840, "company of a player", {0x8b, 0x44, 0x24, 0x04, 0x8b}),
        method<find_person>(0x483c90, "find person", {0x83, 0xec, 0x08, 0x53, 0x55}),
        method<find_furniture_type>(0x489750, "find type of furniture", {0x53, 0x55, 0x8b, 0xe9, 0x56}),
        method<restaurant_of>(0x489820, "restaurant of a company", {0x8b, 0x44, 0x24, 0x04, 0x50}),
        method<count_at_work>(0x48a090, "count people at work", {0x83, 0xec, 0x08, 0x8b, 0x51}),
        method<count_on_the_way>(0x48a130, "count people on the way", {0x83, 0xec, 0x08, 0x53, 0x57}),
        method<count_unemployed>(0x48a200, "count unemployed", {0x51, 0x53, 0x8b, 0xd9, 0x57}),
        method<find_unemployed>(0x48a270, "find unemployed", {0x53, 0x55, 0x8b, 0xe9, 0x56}),
        method<satisfaction>(0x48c7b0, "satisfaction with goods", {0x83, 0xec, 0x20, 0x8b, 0x44}),
        method<may_be_attacked>(0x48e1a0, "may be attacked", {0x8b, 0x44, 0x24, 0x08, 0x56}),
        method<warehouse_of>(0x489850, "warehouse of a company", {0x8b, 0x44, 0x24, 0x04, 0x50}),
        method<list_rival_restaurants>(0x489880, "restaurants of the rivals", {0x6a, 0xff, 0x68, 0x4b, 0x83}),
        {0x489950, "count restaurants in a city", {0x83, 0xec, 0x0c, 0x53, 0x55}, [](Call& c) { c.r.eax = uint32_t(count_restaurants(self(c), ref<City>(c.args[0]).number())); }, 4, true},
        method<direction_of>(0x489b20, "direction of furniture", {0x8b, 0x44, 0x24, 0x08, 0x56}),
        {0x4897c0, "end sprites of furniture", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { get_end_sprites(self(c), int32_t(c.args[0]), int32_t(c.args[1]), ref<int32_t>(c.args[2]), ref<int32_t>(c.args[3])); }, 16, true},
        method<applicant_before>(0x48a2d0, "applicant before", {0x6a, 0xff, 0x68, 0x68, 0x83}),
        method<applicant_after>(0x48a3b0, "applicant after", {0x6a, 0xff, 0x68, 0x88, 0x83}),
        method<find_official>(0x48b960, "find official", {0x53, 0x8b, 0xd9, 0x56, 0x33}),
        {0x489070, "accepted price", {0x51, 0x8b, 0x44, 0x24, 0x08}, [](Call& c) { give_float(accepted_price(ref<City>(c.args[0]), int32_t(c.args[1]))); }, 8, true},
        method<empty_stock>(0x48c060, "empty stock", {0x8b, 0x44, 0x24, 0x04, 0x83}),
        method<share_of_sales>(0x48ca10, "share of sales", {0x83, 0xec, 0x18, 0x53, 0x56}),
        method<has_rival_in_contest>(0x48e060, "has rival in contest", {0x56, 0x57, 0x8b, 0xf1, 0x33}),
        {0x48cc10, "count targets of an attack", {0x83, 0xec, 0x08, 0x8b, 0x91}, [](Call& c) { c.r.eax = uint32_t(count_attack_targets(self(c), ref<int32_t>(c.args[0]), ref<int32_t>(c.args[1]))); }, 8, true},
        method<is_attack_target>(0x48cd40, "is target of an attack", {0x8b, 0x44, 0x24, 0x08, 0x56}),
        {0x48d110, "name of a role", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) {
            const char* const name = role_name(Role(c.args[0]));
            c.r.eax = *name == '?' ? kUnknownRole : at(name);
        }, 4, true},
        {0x48d020, "price of a floor", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) { give_float(floor_price(int32_t(c.args[0]))); }, 4, true},
        {0x48d070, "price of walls", {0x8b, 0x44, 0x24, 0x04, 0x83}, [](Call& c) { give_float(wall_price(int32_t(c.args[0]))); }, 4, true},
        // Many people at once
        method<remove_person>(0x48c860, "remove person", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        method<add_person>(0x482790, "add person", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        {0x482710, "colour of a line", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { c.r.eax = line_colour(int32_t(c.args[0])); }, 4, true},
        method<list_free_guests>(0x48c340, "free guests", {0x6a, 0xff, 0x68, 0xeb, 0x83}),
        method<replace_in_plans>(0x48b420, "replace building in plans", {0x83, 0xec, 0x0c, 0x53, 0x55}),
        method<send_visitors_away>(0x48b500, "send visitors away", {0x51, 0x53, 0x55, 0x8b, 0xe9}),
        method<share_guests>(0x48c6d0, "share guests", {0x83, 0xec, 0x10, 0x8b, 0x81}),
        method<send_travelling>(0x48c400, "send guests travelling", {0x8b, 0x44, 0x24, 0x08, 0x53}),
        method<change_opinions>(0x48c2c0, "change opinions", {0x51, 0x8b, 0x41, 0x50, 0x55}),
        {0x48c1c0, "give up job at a building", {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) { give_up_job_at(ref<Person>(c.args[0]), ptr<Building>(c.args[1]), c.args[2] != 0); }, 12, true},
        {0x48c220, "give up jobs at a building", {0x55, 0x8b, 0xe9, 0x8b, 0x0d}, [](Call& c) { give_up_jobs_at(game(), ptr<Building>(c.args[0]), c.args[1] != 0, ptr<Person>(c.args[2])); }, 12, true},
        {0x48cdd0, "count planned visits", {0x83, 0xec, 0x08, 0x53, 0x8b}, [](Call& c) {
            c.r.eax = uint32_t(count_planned_visits(self(c), ref<Building>(c.args[0]), ref<int32_t[Person::kTimeZones][sim::kGuestGroups]>(c.args[1])));
        }, 8, true},
        method<share_of_visits>(0x48c920, "share of visits", {0x83, 0xec, 0x1c, 0x53, 0x8b}),
        {0x48d530, "best scores", {0x51, 0x53, 0x55, 0x56, 0x8b}, [](Call& c) { count_best_scores(self(c), ref<sim::Ptr<Score>[kCompanies]>(c.args[0])); }, 4, true},
        {0x48d3a0, "money at the start", {0xa1, 0x24, 0xbb, 0x57, 0x00}, [](Call& c) { c.r.eax = uint32_t(start_money(city_work_ports().settings().difficulty)); }, 0, true},
        {0x489b10, "hours of the game", {0x8b, 0x81, 0x94, 0x00, 0x00}, [](Call& c) { c.r.eax = self(c).clock().total_hours; }, 0, true},
        {0x48b3c0, "time of the day", {0x8b, 0x81, 0x94, 0x00, 0x00}, [](Call& c) {
            ref<uint32_t>(c.args[0]) = self(c).clock().hour;
            ref<uint32_t>(c.args[1]) = self(c).clock().shown_step * 5u;
        }, 8, true},
        {0x48b3f0, "quarter and year", {0x8b, 0x81, 0x94, 0x00, 0x00}, [](Call& c) {
            ref<uint32_t>(c.args[0]) = self(c).clock().shown_quarter;
            ref<uint32_t>(c.args[1]) = self(c).clock().year;
        }, 8, true},
        // Messages
        {0x48c000, "message with tag", {0x8b, 0x44, 0x24, 0x04, 0x81}, [](Call& c) { c.r.eax = at(self(c).messages().with_tag(int32_t(c.args[0]))); }, 4, true},
        {0x48c020, "message with tag about building", {0x8b, 0x44, 0x24, 0x08, 0x8b}, [](Call& c) { c.r.eax = at(self(c).messages().with_tag(int32_t(c.args[0]), ptr<Building>(c.args[1]))); }, 8, true},
        {0x48c040, "set tag of message", {0x8b, 0x44, 0x24, 0x08, 0x8b}, [](Call& c) { self(c).messages().set_tag(int32_t(c.args[0]), int32_t(c.args[1])); }, 8, true},
        {0x48e720, "restaurant before", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { c.r.eax = uint32_t(restaurant_before(game(), int32_t(c.args[0]), c.args[1] != 0)); }, 0, true},
        {0x48e790, "restaurant after", {0xa1, 0x70, 0xc6, 0x57, 0x00}, [](Call& c) { c.r.eax = uint32_t(restaurant_after(game(), int32_t(c.args[0]), c.args[1] != 0)); }, 0, true},
        // What happens in the windows
        events<on_help_event>(Window::HelpTopic, "events of help", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_message_event>(Window::Message, "events of a message", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_sound_options_event>(Window::SoundOptions, "events of the sound options", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
    };
    return all;
}
} // namespace

std::span<const Replacement> view_functions() { return functions(); }
void connect_views() {
    set_window_ports(g_ports);
}
void install_views() { install(functions()); }
} // namespace pc2::port
