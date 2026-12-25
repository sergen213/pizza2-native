// The windows of the main menu, the results of a game, the tabs of the views and the dialogs that belong to them.
#include <array>
#include <cstring>
#include <vector>
#include "port/guest_io.h"
#include "port/port.h"
#include "port/views.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/names.h"
#include "sim/player.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kMenu = 0x57c5e0, kArchives = 0x57c5d8, kNames = 0x57ba10, kPortraits = 0x57c5ec, kLibrary = 0x57c5cc;
constexpr addr kEndOfStartList = 0x4cde30, kEndOfViewList = 0x4ce3b0, kMenuQuestion = 0x4ce2b0;
addr at(const void* p) { return to_guest(p); }
addr readable(const char* text) { return reinterpret_cast<uintptr_t>(text) < kArenaEnd ? at(text) : at(std::strcpy(&scratch<char>(), text)); }

// A key of the registry, with the original's class for it.
class RegistryKey {
public:
    RegistryKey() {
        constexpr uint32_t kLocalMachine = 0x80000002;
        constexpr addr kName = 0x563c5c;                    // of the game
        ref<uint32_t>(key_.at()) = 0;
        is_open_ = thiscall(0x4031b0, key_.at(), {kLocalMachine, kName}) != 0;
    }
    ~RegistryKey() { thiscall(0x4032e0, key_.at()); }
    bool read(const char* name, void* to, uint32_t bytes) {
        if (!is_open_) return false;
        const addr value = thiscall(0x403200, key_.at(), {readable(name), key_.at(4)});
        if (!value) return false;
        std::memcpy(to, ptr(value), std::min(ref<uint32_t>(key_.at(4)), bytes));
        sim::host().release(ptr(value));
        return true;
    }
    void write(const char* name, const void* from, uint32_t bytes) {
        constexpr uint32_t kText = 0x200;                   // place in the scratch memory, behind the name
        if (is_open_) thiscall(0x4032a0, key_.at(), {readable(name), at(std::memcpy(&scratch<uint8_t>(kText), from, bytes)), bytes});
    }
private:
    StackMemory key_{8};
    bool is_open_;
};

struct Ports final : MenuPorts {
    static uint32_t on(Game& g, addr method, std::initializer_list<uint32_t> arguments = {}) { return thiscall(method, at(&g), arguments); }

    MenuState& state() override { return ref<MenuState>(0x57dd00); }
    GameSettings& settings() override { return ref<GameSettings>(0x57bb20); }
    UserOptions& options() override { return ref<UserOptions>(0x57b8a8); }
    MenuPage page() override { return ref<MenuPage>(0x57c5b8); }
    MenuPage& next_page() override { return ref<MenuPage>(0x56386c); }
    GameEnd& game_end() override { return ref<GameEnd>(0x57c5c0); }
    int32_t& film_plays() override { return ref<int32_t>(0x56b40c); }
    List& campaign_cities() override { return ref<List>(0x57c590); }
    int32_t& result_subject() override { return ref<int32_t>(0x56b270); }
    bool& curve_is_shown(int32_t company) override { return ref<bool>(0x56b250 + uint32_t(company)); }
    // The logos and colours of a new game are mixed; the companies have the first ones.
    int32_t spare_logo() override { return ref<int32_t>(0x57b768 + kCompanies * 4); }
    int32_t spare_colour() override { return ref<int32_t>(0x57c258 + kCompanies * 4); }
    void write_options() override { call(0x406cd0); }
    void end_program() override {
        constexpr addr kSetEvent = 0x55c094, kEnd = 0x57c0d8;
        call(ref<addr>(kSetEvent), {ref<uint32_t>(kEnd)});
    }
    void close_upper_page() override { call(0x4052a0); }
    void show_notice(const char* button, const char* text) override { call(0x406d70, {at(button), at(text)}); }
    void play_film(gui::Window* behind, const char* file) override { call(0x4ce9d0, {at(behind), readable(file)}); }
    void set_map_detail(int32_t v) override { ref<uint8_t>(ref<addr>(kLibrary) + 0x2bf48) = uint8_t(v); }

    bool read_record(const char* name, Records& r) override { return RegistryKey().read(name, &r, sizeof r); }
    void write_record(const char* name, const Records& r) override { RegistryKey().write(name, &r, sizeof r); }
    void each_loose_city(const std::function<void(const char*)>& f) override {
        constexpr addr kFindFirst = 0x55c070, kFindNext = 0x55c06c, kClose = 0x55c0b0, kPattern = 0x56b344;
        constexpr uint32_t kNone = uint32_t(-1), kBytes = 0x140, kName = 0x2c;
        const StackMemory found(kBytes);
        const uint32_t search = call(ref<addr>(kFindFirst), {kPattern, found.at()});
        if (search == kNone) return;
        do f(ptr<char>(found.at(kName))); while (call(ref<addr>(kFindNext), {search, found.at()}));
        call(ref<addr>(kClose), {search});
    }
    void list_saved_games(List& to) override { call(0x4a1940, {at(&to), 0}); }
    bool delete_file(const char* name) override { return call(0x54f613, {at(name)}) == 0; }
    uint32_t end_of_saved_games(bool in_view) override { return in_view ? kEndOfViewList : kEndOfStartList; }
    uint32_t question_handler() override { return kMenuQuestion; }

    void show_portrait(gui::Window& w, int32_t id, int32_t look, const int32_t (&p)[4]) override {
        const auto& [hair, eyes, mouth, head] = p;
        thiscall(0x54b970, ref<addr>(kPortraits), {at(&w), uint32_t(id), uint32_t(look), uint32_t(head), uint32_t(eyes), uint32_t(hair), uint32_t(mouth)});
    }
    int32_t portrait_count(int32_t part) override { return ref<int32_t>(0x58557c + uint32_t(part) * 4); }
    NameTable& names() override { return ref<NameTable>(ref<addr>(kNames)); }
    NameTable* load_names(const char* file) override {
        const addr memory = at(sim::host().allocate(sizeof(NameTable)));
        const StackMemory error(4);
        thiscall(0x402cf0, memory, {ref<addr>(kArchives), readable(file), error.at()});
        return ref<uint32_t>(error.at()) ? nullptr : ptr<NameTable>(memory);        // the original forgets the memory then
    }

    int32_t& marked_line() override { return ref<int32_t>(0x56b154); }
    void keep_chosen_line(Game& g) override { on(g, 0x483120); }
    uint32_t open_headquarters_page(Game& g) override { return on(g, 0x4848b0); }
    uint32_t open_administration_page(Game& g) override { return on(g, 0x484a90); }
    void resume(Game& g) override { on(g, 0x488d20); }
    void play_company(Game& g, int32_t player) override { on(g, 0x48c160, {uint32_t(player)}); }
    void total_scores(Game& g, sim::Ptr<Score> (&to)[6]) override { on(g, 0x48d530, {at(to)}); }
    void enter_record(Game& g) override { on(g, 0x48e270); }
    void keep_player(Game& g) override { on(g, 0x48e0b0); }
    void forget_mission(Game& g) override { thiscall(0x503280, at(g.player(0)->missions().get())); }
    void pay_other(Company& c, float amount) override { thiscall(0x4e0b60, at(&c), {23, bits(amount), 0, uint32_t(-1)}); }
    void earn_other(Company& c, float amount) override { thiscall(0x4e0c40, at(&c), {25, bits(amount), uint32_t(-1), 0}); }
    bool owns_recipe(Company& c, Recipe* r) override { return int32_t(thiscall(0x4dde70, at(&c), {at(r)})) != -1; }
    uint8_t& holds_ingredient() override { return ref<uint8_t>(0x57ca2c); }
} g_ports;

const std::vector<Replacement>& functions() {
    static const std::vector<Replacement> all{
        // Dialogs
        plain<fill_player_status>(0x4c5fc0, "fill status of the computer players", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_chosen_player>(0x4c5e80, "show status of a computer player", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        events<on_player_status_event>(Window::ComputerPlayerStatus, "events of the computer players", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_not_fulfilled_event>(Window::MissionNotFulfilled, "events of the end of a mission", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        plain<on_pause_event>(0x4c63f0, "events of a pause", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_question_event>(Window::ConfirmEndGame, "events of a question", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        events<on_text_request_event>(Window::Request, "events of a line of text", {0x8b, 0x44, 0x24, 0x0c, 0x83}),
        events<on_line_list_event>(Window::ChooseFromList, "events of a list", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_town_list_event>(Window::ChooseTown, "events of a list of towns", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_tutorial_event>(Window::MissionText, "events of the tutorial", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_offer_event>(Window::MissionOffer, "events of an offered mission", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_mission_failed_event>(Window::MissionFailed, "events of a lost mission", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_notice_event>(Window::PleaseWaitWithProgress, "events of a notice", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        // The main menu
        plain<on_main_menu_event>(0x4ceb80, "events of the main menu", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        plain<fill_briefing>(0x4cdac0, "fill briefing", {0xa1, 0xc0, 0xc5, 0x57, 0x00}),
        plain<on_briefing_event>(0x4cdcb0, "events of the briefing", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        plain<fill_character>(0x4c7110, "fill character", {0x53, 0x8b, 0x5c, 0x24, 0x08}),
        events<on_character_event>(Window::CharacterSelection, "events of the character", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        plain<fill_start_options>(0x4c7d80, "fill options", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        events<on_start_options_event>(Window::StartOptions, "events of the options", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        plain<fill_free_game>(0x4cbcd0, "fill free game", {0x83, 0xec, 0x24, 0x53, 0x55}),
        events<on_free_game_event>(Window::FreeGame, "events of a free game", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_free_game_list_event>(Window::MissionGoals, "events of the list of a free game", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        {0x4cb950, "read record", {0x6a, 0xff, 0x68, 0xb8, 0x8b}, [](Call& c) { c.r.eax = RegistryKey().read(ptr<char>(c.args[0]), ptr(c.args[1]), sizeof(Records)); }, 0, true},
        {0x4cba60, "write record", {0x6a, 0xff, 0x68, 0xd8, 0x8b}, [](Call& c) { RegistryKey().write(ptr<char>(c.args[0]), ptr(c.args[1]), sizeof(Records)); c.r.eax = 1; }, 0, true},
        // Saved games
        plain<fill_start_load_game>(0x4cded0, "fill list of saved games", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<fill_load_game_screen>(0x4ce450, "fill list of saved games in game", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<forget_saved_games>(kEndOfStartList, "end of list of saved games", {0x68, 0x84, 0xdf, 0x57, 0x00}),
        plain<forget_saved_games_in_view>(kEndOfViewList, "end of list of saved games in game", {0x68, 0x88, 0xdf, 0x57, 0x00}),
        plain<on_menu_question_event>(kMenuQuestion, "events of a question in the main menu", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_start_load_game_event>(Window::StartLoadGame, "events of the saved games", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_load_game_screen_event>(Window::LoadGameScreen, "events of the saved games in game", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        // Results
        plain<fill_result_curves>(0x4c86f0, "fill curves of the companies", {0x81, 0xec, 0x08, 0x01, 0x00}),
        events<on_result_curves_event>(Window::ResultCurves, "events of the curves", {0x8b, 0x44, 0x24, 0x0c, 0x55}),
        plain<fill_result_points>(0x4ca880, "fill points of the companies", {0x81, 0xec, 0x0c, 0x01, 0x00}),
        events<on_result_points_event>(Window::ResultPoints, "events of the points", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        // Tabs
        plain<mark_town_tabs>(0x4cec60, "tabs of a town", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
        plain<mark_headquarters_tabs>(0x4cefe0, "tabs of the headquarters", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
        plain<mark_administration_tabs>(0x4cf380, "tabs of the administration", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
        plain<mark_restaurant_tabs>(0x4cf690, "tabs of a restaurant", {0x83, 0xec, 0x08, 0xa1, 0x70}),
        plain<mark_rival_tabs>(0x4cfa20, "tabs of a rival", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<mark_recipe_tabs>(0x4cfc80, "tabs of the recipes", {0x51, 0xa1, 0x70, 0xc6, 0x57}),
        plain<mark_statistics_tabs>(0x4d0040, "tabs of the statistics", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<mark_option_tabs>(0x4d01c0, "tabs of the options", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        events<on_town_tabs_event>(Window::TownTabs, "events of the tabs of a town", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_headquarters_tabs_event>(Window::HeadquartersTabs, "events of the tabs of the headquarters", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_administration_tabs_event>(Window::AdministrationTabs, "events of the tabs of the administration", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_restaurant_tabs_event>(Window::BranchTabs, "events of the tabs of a restaurant", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
    };
    return all;
}
} // namespace

std::span<const Replacement> menu_view_functions() { return functions(); }
void connect_menu_views() { set_menu_ports(g_ports); }
void install_menu_views() { install(functions()); }
} // namespace pc2::port
