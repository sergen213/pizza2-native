// The windows of the town, the headquarters, the options, the statistics and the glossary.
#include <cstring>
#include <vector>
#include "port/guest_io.h"
#include "port/port.h"
#include "port/views.h"
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/gui_window.h"
#include "sim/map.h"
#include "sim/new_list.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/score.h"
#include "sim/sprite_library.h"
#include "sim/view_pages_town.h"
#include "sim/view_saves.h"
#include "sim/view_town_ports.h"

namespace pc2::port {
using namespace guest;
namespace {
using namespace sim;
constexpr addr kGame = 0x57c670, kLibrary = 0x57c5cc;
addr at(const void* p) { return to_guest(p); }
uint32_t u(int32_t v) { return uint32_t(v); }
addr game_at() { return ref<addr>(kGame); }

// A text for original code, which cannot reach the native stack.
class Text {
public:
    explicit Text(const char* s) : memory_(uint32_t(std::strlen(s)) + 1) { std::strcpy(ptr<char>(memory_.at()), s); }
    addr at() const { return memory_.at(); }
private:
    StackMemory memory_;
};

// A stream of the original's library that reads a file.
class Save final : public TownViewPorts::Loading {
public:
    void open(const char* path) {
        constexpr uint32_t kBytes = 0x5c, kReadBinary = 0xa1;
        const Text name(path);
        stream_ = thiscall(0x54cc99, call(0x54e221, {kBytes}), {name.at(), kReadBinary, ref<uint32_t>(ref<addr>(0x55cc38)), 1});
    }
    void close() {
        const addr ios = ios_at();
        thiscall(ref<addr>(ref<addr>(ios)), ios, {1});
        stream_ = 0;
    }
    bool good() override { constexpr uint32_t kFailed = 6; return !(ref<uint8_t>(ios_at() + 8) & kFailed); }
    void skip(uint32_t bytes) override {
        const StackMemory unused(bytes);
        thiscall(0x54cbc1, stream_, {unused.at(), bytes});
    }
    bool load(Game& g, const char*& error) override { return thiscall(0x488110, at(&g), {stream_, at(&error)}) != 0; }
private:
    addr ios_at() const { return stream_ + ref<uint32_t>(ref<addr>(stream_) + 4); }
    addr stream_ = 0;
};

struct Ports final : TownViewPorts {
    // Companies
    bool pay(Company& c, Expense e, float amount, bool only_with_cover) override { return uint8_t(thiscall(0x4e0b60, at(&c), {u(int32_t(e)), bits(amount), only_with_cover, u(kAll)})) != 0; }
    double income(Company& c, int32_t kind, int32_t year, int32_t quarter) override { return number(0x4e09e0, c, {u(kind), u(year), u(quarter)}); }
    double expenses(Company& c, int32_t kind, int32_t year, int32_t quarter) override { return number(0x4e0aa0, c, {u(kind), u(year), u(quarter)}); }
    double profit(Company& c, int32_t year, int32_t quarter) override { return number(0x4e0df0, c, {u(year), u(quarter)}); }
    const char* account_name(Company& c, int32_t kind, int32_t year, int32_t quarter) override { return ptr<char>(thiscall(0x4e0880, at(&c), {u(kind), u(year), u(quarter)})); }
    int32_t restaurants_in(Company& c, int32_t city) override { return ask(0x4de6c0, c, {u(city)}); }
    static bool is_counted(CompanyGraph g) { return g == CompanyGraph::GuestsOfDay || g == CompanyGraph::CapacityOfDay || g == CompanyGraph::Guests; }
    double graph(Company& c, CompanyGraph g, int32_t line, int32_t time, Restaurant* only) override {
        constexpr addr kFunctions[] = {0x4de1a0, 0x4de280, 0x4de600, 0x4de210, 0x4de470, 0x4de4f0};
        return figure(g, kFunctions[int(g)], c, {u(line), u(time), at(only)});
    }
    double highest(Company& c, CompanyGraph g, Restaurant* only) override {
        constexpr addr kFunctions[] = {0x4de0d0, 0x4de300, 0x4de670, 0x4de120, 0x4de360, 0x4de570};
        return figure(g, kFunctions[int(g)], c, {at(only)});
    }
    int32_t recipes_on_menu(Company& c) override { return ask(0x4ddde0, c); }
    Recipe* recipe_on_menu(Company& c, int32_t position) override { return ptr<Recipe>(thiscall(0x4dde30, at(&c), {u(position)})); }
    int32_t menu_position(Company& c, Recipe& r) override { return ask(0x4ddeb0, c, {at(&r)}); }
    Recipe* most_sold(Company& c, const uint8_t* groups, Restaurant* only) override { return ptr<Recipe>(thiscall(0x4ddfb0, at(&c), {at(groups), at(only)})); }
    Recipe* best_earner(Company& c, const uint8_t* groups, Restaurant* only) override { return ptr<Recipe>(thiscall(0x4de030, at(&c), {at(groups), at(only)})); }
    uint32_t recipe_colour(int32_t menu_position) override { return thiscall(0x482710, game_at(), {u(menu_position)}); }
    // Guards and crime
    int32_t trait(Company& c, Role r, Trait t) override { return ask(0x4e25b0, c, {u(int32_t(r)), u(int32_t(t))}); }
    int32_t available(Company& c, Role r) override { return ask(0x4e1d40, c, {u(int32_t(r))}); }
    int32_t guards_of(Company& c, Restaurant& r) override { return ask(0x4e2750, c, {at(&r), u(int32_t(Role::Guard))}); }
    int32_t guard_training_price(Company& c) override { return ask(0x4e3610, c); }
    int32_t thug_training_price(Company& c) override { return ask(0x4e3820, c); }
    int32_t gangster_training_price(Company& c) override { return ask(0x4e3890, c); }
    bool buy_guard_training(Company& c) override { return uint8_t(thiscall(0x4e3660, at(&c))) != 0; }
    void train_thugs(Company& c) override { thiscall(0x4e2950, at(&c)); }
    void train_gangsters(Company& c) override { thiscall(0x4e28e0, at(&c)); }
    void hire(Company& c, int32_t person, Role r) override { thiscall(0x4e2080, at(&c), {u(person), u(int32_t(r))}); }
    void dismiss(Company& c, int32_t person) override { thiscall(0x4e2110, at(&c), {u(person)}); }
    bool staff_report(Company& c, Company* where, int32_t place, int32_t (&counts)[8], char* tasks) override { return uint8_t(thiscall(0x4e33a0, at(&c), {at(where), u(place), at(counts), at(tasks)})) != 0; }
    int32_t first_target(Game& g, int32_t& place, int32_t& company) override { return int32_t(thiscall(0x48cc10, at(&g), {at(&place), at(&company)})); }
    bool is_target(Game& g, int32_t place, int32_t company) override { return uint8_t(thiscall(0x48cd40, at(&g), {u(place), u(company)})) != 0; }
    void show_own_people(gui::Window& w) override { call(0x4bf730, {at(&w)}); }
    void start_protection(Company& payer, int32_t by) override { thiscall(0x4e3dd0, at(&payer), {u(by)}); }
    void end_protection(Company& payer, int32_t by, int32_t ended_by) override { thiscall(0x4e3d80, at(&payer), {u(by), u(ended_by), 1}); }
    // Advertising
    AdCampaign& company_advertising(Company& c) override { return ref<AdCampaign>(thiscall(0x4e34e0, at(&c))); }
    AdCampaign* advertising_of(Company& c, int32_t restaurant) override { return ptr<AdCampaign>(thiscall(0x4e34a0, at(&c), {u(restaurant)})); }
    void start(AdCampaign& a, bool on, int32_t company) override { thiscall(0x50fb70, at(&a), {on, u(company)}); }
    int32_t strength(AdCampaign& a) override { return int32_t(thiscall(0x50f7f0, at(&a), {u(kAll)})); }
    int32_t rating(AdCampaign& a, int32_t company, int32_t group) override { return int32_t(thiscall(0x50f870, at(&a), {u(company), u(group)})); }
    int32_t expected_effect(AdCampaign& a, int32_t company) override { return int32_t(thiscall(0x50fba0, at(&a), {u(company)})); }
    int32_t bar_length(AdCampaign& a, int32_t rating) override { return int32_t(thiscall(0x50fbe0, at(&a), {u(rating)})); }
    // The game
    void pause(Game& g) override { thiscall(0x488cc0, at(&g)); }
    void resume(Game& g) override { thiscall(0x488d20, at(&g)); }
    int32_t own_restaurants_in(Game& g, int32_t city) override { return int32_t(thiscall(0x486e20, at(&g), {u(city), u(kAll)})); }
    int32_t company_before(Game& g, int32_t number) override { return int32_t(thiscall(0x486ec0, at(&g), {u(number), 0})); }
    int32_t company_after(Game& g, int32_t number) override { return int32_t(thiscall(0x486e60, at(&g), {u(number), 0})); }
    int32_t count_people(Game& g, Role r) override { return int32_t(thiscall(0x486910, at(&g), {u(int32_t(r))})); }
    int32_t count_guests(Game& g) override {
        List* const guests = ptr<List>(thiscall(0x48c340, at(&g)));
        const int32_t count = guests->live;
        delete_list(guests);
        return count;
    }
    void count_scores(Game& g, sim::Ptr<Score> (&now)[kCompanies]) override { thiscall(0x48d530, at(&g), {at(now)}); }
    void remember_player(Game& g) override { thiscall(0x48e0b0, at(&g)); }
    void show_time(Game& g, gui::Window* w) override { thiscall(0x488a10, at(&g), {at(w)}); }
    void count_neighbours(Game& g, Building& b, int32_t radius, int32_t (&counts)[kGuestGroups]) override {
        const StackMemory result(sizeof counts);
        thiscall(0x48d2b0, at(&g), {at(&b), u(radius), result.at()});
        std::memcpy(counts, ptr<int32_t>(result.at()), sizeof counts);
    }
    void show_neighbours(gui::Window& w, int32_t id, const int32_t (&counts)[kGuestGroups]) override {
        const StackMemory copy(sizeof counts);
        std::memcpy(ptr<int32_t>(copy.at()), counts, sizeof counts);
        thiscall(0x48b1b0, game_at(), {at(&w), u(id), copy.at()});
    }
    void show_building(gui::Window& w, int32_t id, Building& b) override { call(0x4bf120, {at(&w), u(b.sprite()), 1, u(id), u(-1), at(&b)}); }
    void note(Missions& m, int32_t what) override { thiscall(0x503250, at(&m), {u(what), u(-1)}); }
    void check(Missions& m, int32_t what) override { thiscall(0x502f10, at(&m), {u(what), u(-1), u(-1)}); }
    const Picked& pick(City& c, int32_t x, int32_t y) override { return ref<Picked>(thiscall(0x4d6770, at(&c), {u(x), u(y)})); }
    int32_t select_building(Game& g, Building& b) override { return int32_t(thiscall(0x483fd0, at(&g), {at(&b), 0, 0, 0})); }
    void show_portrait(gui::Window& w, int32_t id, Employee& e) override { call(0x54bb00, {at(&w), u(id), at(&e)}); }
    void set_zoom(Game& g, int32_t zoom) override { thiscall(0x485a80, at(&g), {u(zoom)}); }
    int32_t zoom_steps(Game& g) override { return int32_t(thiscall(0x485ac0, at(&g))); }
    void limit_view(Map& m) override { thiscall(0x4ed0a0, at(&m)); }
    void refresh_small_map(Game& g) override { thiscall(0x48b600, at(&g)); }
    void click_right(Game& g, gui::Window& w, int32_t id, int32_t note, uint32_t value) override { thiscall(0x4894d0, at(&g), {at(&w), u(id), u(note), value}); }
    // Windows
    bool position(gui::Window& w, int32_t id, int32_t& x, int32_t& y) override {
        const StackMemory result(8);
        const bool found = thiscall(0x5314a0, at(&w), {u(id), result.at(), result.at(4)}) != 0;
        if (found) {
            x = ref<int32_t>(result.at());
            y = ref<int32_t>(result.at(4));
        }
        return found;
    }
    uint32_t open_statistics_page(Game& g) override { return thiscall(0x484de0, at(&g)); }
    uint32_t open_options_page(Game& g) override { return thiscall(0x484f60, at(&g)); }
    void mark_options_tab(gui::Window* tabs) override { call(0x4d01c0, {at(tabs)}); }
    void mark_statistics_tab(gui::Window* tabs) override { call(0x4d0040, {at(tabs)}); }
    void show_police(gui::Window& w) override { call(0x4c4e30, {at(&w)}); }
    void on_police_event(gui::Window& w, int32_t id, int32_t note, uint32_t value) override { call(0x4c4eb0, {at(&w), u(id), u(note), value}); }
    void at_end(gui::Window& w, Page p) override {
        constexpr addr kFunctions[] = {0x4a0a60, 0x4a1af0, 0x4a2480, 0x4a6f80, 0x4a9080, 0x48e0a0, 0x4ac440, 0x4b0000, 0x4b0d20, 0x4b3d20, 0x4b50f0}; // by Page
        w.end_function = kFunctions[int(p)];
        w.end_argument = 0;
    }
    // Saved games
    bool load_game(const char* path) override { return call(0x4a0b80, {Text(path).at()}) != 0; }
    bool save_game(Game& g, const char* title, int32_t number) override { return thiscall(0x487520, at(&g), {Text(title).at(), u(number)}) != 0; }
    const char*& load_error() override { return ref<const char*>(0x57cdac); }
    std::vector<std::string> saved_games(const char* pattern) override {
        constexpr addr kFindFirst = 0x55c070, kFindNext = 0x55c06c, kFindClose = 0x55c0b0; // imports
        constexpr uint32_t kFound = 0x140, kName = 0x2c, kNone = 0xffffffff; // WIN32_FIND_DATA
        std::vector<std::string> names;
        const Text path(pattern);
        const StackMemory found(kFound);
        const uint32_t search = call(ref<addr>(kFindFirst), {path.at(), found.at()});
        if (search == kNone) return names;
        do names.emplace_back(ptr<char>(found.at(kName))); while (call(ref<addr>(kFindNext), {search, found.at()}));
        call(ref<addr>(kFindClose), {search});
        return names;
    }
    bool read_head(const char* path, SaveHead& head) override {
        const uint32_t file = open_file(path);
        if (!file) return false;
        const StackMemory bytes(sizeof head);
        call(0x54e978, {bytes.at(), 1, sizeof head, file});
        call(0x54dee4, {file});
        std::memcpy(&head, ptr<SaveHead>(bytes.at()), sizeof head);
        return true;
    }
    bool file_exists(const char* path) override {
        const uint32_t file = open_file(path);
        if (file) call(0x54dee4, {file});
        return file != 0;
    }
    bool remove_file(const char* path) override { return call(kUnlink, {Text(path).at()}) == 0; }
    void format_date(const SaveHead::Time& when, char (&date)[64], char (&time)[64]) override {
        constexpr addr kDate = 0x55c0ac, kTime = 0x55c060;  // imports
        constexpr uint32_t kUserLanguage = 0x800, kShortDate = 1, kNoSeconds = 2, kText = sizeof when;
        const StackMemory memory(kText + sizeof date);
        ref<SaveHead::Time>(memory.at()) = when;
        const auto format = [&](addr import, uint32_t style, char (&to)[64]) {
            ref<char>(memory.at(kText)) = 0;
            call(ref<addr>(import), {kUserLanguage, style, memory.at(), 0, memory.at(kText), sizeof to});
            std::memcpy(to, ptr<char>(memory.at(kText)), sizeof to);
        };
        format(kDate, kShortDate, date);
        format(kTime, kNoSeconds, time);
    }
    void show_loading(bool on) override {
        constexpr uint32_t kHourglass = 0x7f02, kArrow = 0x7f00, kClassCursor = uint32_t(-12), kCursorChanged = 0x400;
        if (on) call(0x406910, {0});
        const addr window = ref<addr>(0x57c5d0);
        const uint32_t cursor = call(ref<addr>(0x55c278), {0, on ? kHourglass : kArrow});
        call(ref<addr>(0x55c254), {window, kClassCursor, cursor});
        call(ref<addr>(0x55c264), {window, kCursorChanged, 0, cursor});
        if (!on) call(0x406a60);
    }
    Loading& open_save(const char* path) override {
        save_.open(path);
        return save_;
    }
    void close_save() override { save_.close(); }
    void lock(Game& g) override { thiscall(0x486be0, at(&g), {1}); }
    void unlock(Game& g) override { thiscall(0x486e00, at(&g)); }
    void clear(Game& g) override { thiscall(0x487310, at(&g)); }
    // Graphics
    void set_darkness(Game& g, float darkness) override { thiscall(0x485700, at(&g), {bits(darkness)}); }
    float darkness() override { return ref<float>(0x57ba00); }
    SpriteLibrary& library() override { return ref<SpriteLibrary>(ref<addr>(kLibrary)); }
    Surface& display() override { return ref<Surface>(ref<addr>(0x57c5c8)); }

private:
    static constexpr addr kUnlink = 0x54f613;
    static int32_t ask(addr function, Company& c, std::initializer_list<uint32_t> arguments = {}) { return int32_t(thiscall(function, at(&c), arguments)); }
    static double number(addr function, Company& c, std::initializer_list<uint32_t> arguments) {
        thiscall(function, at(&c), arguments);
        return take_float();
    }
    static double figure(CompanyGraph g, addr function, Company& c, std::initializer_list<uint32_t> arguments) { return is_counted(g) ? ask(function, c, arguments) : number(function, c, arguments); }
    static uint32_t open_file(const char* path) {
        constexpr addr kReadBinary = 0x563184;              // "rb"
        return call(0x54dfe0, {Text(path).at(), kReadBinary});
    }
    Save save_;
} g_ports;

template <class T> T& global(addr a) { return ref<T>(a); }
int32_t& number_at(addr a) { return ref<int32_t>(a); }
TownViewState& state() {
    using Path = char[260];
    static TownViewState all{
        .preview = global<sim::Ptr<Sprite>>(0x57cda4), .preview_daylight = global<sim::Ptr<Sprite>>(0x57cda8), .darkest = number_at(0x568c78),
        .load = {global<sim::Ptr<List>>(0x57cdb4), number_at(0x57cdb0), number_at(0x57cebc), global<Path>(0x57cdb8)},
        .save = {global<sim::Ptr<List>>(0x57cfc8), number_at(0x57cfc4), number_at(0x57cfcc), global<Path>(0x57cec0)},
        .last_save = number_at(0x568d00), .last_title = global<char[64]>(0x57cfd0),
        .autosave_minutes = number_at(0x57b9f0), .autosaves = number_at(0x57b9f8), .scrolls_reversed = number_at(0x57ba08),
        .extension_cost = number_at(0x57d010),
        .target = {number_at(0x568ef0), number_at(0x568ef4), number_at(0x57d018), number_at(0x57d014), global<sim::Ptr<Restaurant>>(0x57d01c), global<char[512]>(0x57d020), global<int32_t[8]>(0x57d220)},
        .payers = {global<uint8_t[kCompanies]>(0x57d240), number_at(0x57d248), global<int32_t[kCompanies]>(0x57d24c)},
        .first_guarded = number_at(0x57d264),
        .site = {number_at(0x57d268), number_at(0x57d26c), number_at(0x57d270), number_at(0x57d274)},
        .rent = {number_at(0x57d278), global<sim::Ptr<Building>>(0x57d27c), number_at(0x57d280), number_at(0x57d284), global<sim::Ptr<List>>(0x57d288), global<sim::Ptr<int32_t>>(0x57d28c), global<sim::Ptr<City>>(0x57d290), number_at(0x57d294)},
        .advertising = {global<uint8_t>(0x57d298), global<int32_t[90]>(0x57d29c), global<int32_t[90]>(0x57d404), global<sim::Ptr<AdCampaign>>(0x57d56c), number_at(0x57d570)},
        .town_views = number_at(0x5692d0), .statistics_views = number_at(0x56a800), .zoom = number_at(0x57c66c),
        .settings = global<GameSettings>(0x57bb20), .campaign_city = number_at(0x57bb40), .campaign_cities = global<List>(0x57c590),
        .city_name = global<char[16]>(0x57bb44), .file_to_load = global<char[64]>(0x57bb54), .after_game = number_at(0x57c5c0), .protection_money = number_at(0x57c254),
        .first_year = number_at(0x57dfbc),
        .balance = {number_at(0x569354), number_at(0x57d5c8), number_at(0x57d5d0), number_at(0x57d5d4), number_at(0x569358), number_at(0x57d5cc), global<float>(0x57d574), global<float[20]>(0x57d578)},
        .branches = {number_at(0x56951c), number_at(0x57d62c), number_at(0x57d630), number_at(0x57d634), global<float>(0x57d5d8), global<float[20]>(0x57d5dc), global<sim::Ptr<gui::Font>>(0x57d638)},
        .companies = {global<sim::Ptr<Score>[kCompanies]>(0x57d66c), global<sim::Ptr<gui::Font>>(0x57d684), global<uint8_t[kCompanies]>(0x56a644), number_at(0x56a68c)},
        .staff = {number_at(0x57d688), global<sim::Ptr<Company>>(0x57d68c), global<sim::Ptr<gui::Font>>(0x57d690), number_at(0x56a6d0), number_at(0x56a6d4), number_at(0x56a6d8)},
        .recipes = {number_at(0x57d694), global<sim::Ptr<gui::Font>>(0x57d698), number_at(0x57d69c), global<sim::Ptr<int32_t>>(0x57d6a0), global<sim::Ptr<List>>(0x57d6a4), global<uint8_t[12]>(0x56a734), global<int32_t[20]>(0x56a760), number_at(0x56a7d4)},
        .statistics = {number_at(0x57d6a8), global<sim::Ptr<Company>>(0x57d6ac)},
        .building = number_at(0x57d63c),
        .houses = {number_at(0x57d640), number_at(0x57d644), number_at(0x57d648), number_at(0x57d64c)},
        .persons = {number_at(0x57d658), number_at(0x57d65c), number_at(0x57d668), number_at(0x57d664)},
        .icons = {number_at(0x57d650), number_at(0x57d654)},
        .person_variant = number_at(0x57d660)};
    return all;
}

template <void (*Fn)(Reader&)> Replacement loads(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileReader r(c.args[0]); Fn(r); }, 0, true};
}
template <void (*Fn)(Writer&)> Replacement saves(addr function, const char* name, std::array<uint8_t, 5> expected) {
    return {function, name, expected, [](Call& c) { FileWriter w(c.args[0]); Fn(w); }, 0, true};
}
const std::vector<Replacement>& functions() {
    static const std::vector<Replacement> all{
        // What happens in the windows
        events<on_graphic_options_event>(Window::GraphicOptions, "events of graphic options", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_load_game_event>(Window::LoadGame, "events of load game", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_save_game_event>(Window::SaveGame, "events of save game", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_game_options_event>(Window::GameOptions, "events of game options", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_headquarters_extension_event>(Window::HeadquartersExpansion, "events of headquarters extension", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_syndicate_event>(Window::Syndicate, "events of syndicate", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_headquarters_event>(Window::HeadquartersInformation, "events of headquarters", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_guards_event>(Window::HeadquartersGuards, "events of guards", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_construct_building_event>(Window::ConstructBuilding, "events of construct building", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_town_balance_event>(Window::TownBalance, "events of town balance", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_character_event>(Window::TownCharacters, "events of character", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_town_information_event>(Window::TownInformation, "events of town information", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_rent_building_event>(Window::RentBuilding, "events of rent building", {0x8b, 0x44, 0x24, 0x0c, 0x81}),
        events<on_town_aims_event>(Window::TownAims, "events of town aims", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_town_advertising_event>(Window::TownAdvertising, "events of town advertising", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_town_screen_event>(Window::TownScreen, "events of town screen", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_town_administration_event>(Window::TownAdministration, "events of town administration", {0x8b, 0x44, 0x24, 0x0c, 0x56}),
        events<on_town_police_event>(Window::TownPolice, "events of town police", {0x8b, 0x44, 0x24, 0x10, 0x8b}),
        events<on_balance_statistics_event>(Window::StatisticsBalance, "events of balance statistics", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_branch_statistics_event>(Window::StatisticsBranches, "events of branch statistics", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_glossary_buildings_event>(Window::GlossaryBuildings, "events of glossary buildings", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_glossary_houses_event>(Window::GlossaryHouses, "events of glossary houses", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_glossary_icons_event>(Window::GlossaryIcons, "events of glossary icons", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_glossary_persons_event>(Window::GlossaryPersons, "events of glossary persons", {0x8b, 0x44, 0x24, 0x0c, 0x48}),
        events<on_company_statistics_event>(Window::StatisticsCompanies, "events of company statistics", {0x8b, 0x44, 0x24, 0x0c, 0x53}),
        events<on_staff_statistics_event>(Window::StatisticsStaff, "events of staff statistics", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_recipe_statistics_event>(Window::StatisticsRecipes, "events of recipe statistics", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        events<on_statistics_screen_event>(Window::StatisticsScreen, "events of statistics screen", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        // Options and saved games
        plain<fill_load_game>(0x4a0a70, "fill page to load a game", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<end_load_game>(0x4a0a60, "end of page to load a game", {0x68, 0xb4, 0xcd, 0x57, 0x00}),
        plain<fill_save_game>(0x4a1b00, "fill page to save the game", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<end_save_game>(0x4a1af0, "end of page to save the game", {0x68, 0xc8, 0xcf, 0x57, 0x00}),
        plain<load_saved_game>(0x4a0b80, "load saved game", {0x6a, 0xff, 0x68, 0x2e, 0x88}),
        plain<first_free_save>(0x4a13e0, "first free saved game", {0x81, 0xec, 0x04, 0x01, 0x00}),
        plain<has_saved_games>(0x4a1450, "are there saved games", {0x81, 0xec, 0x18, 0x01, 0x00}),
        plain<add_saved_games>(0x4a1570, "add saved games to a list", {0x6a, 0xff, 0x68, 0x5c, 0x88}),
        plain<list_saved_games>(0x4a1940, "list saved games", {0x64, 0xa1, 0x00, 0x00, 0x00}),
        plain<delete_list_of_games>(0x4a1aa0, "delete list of saved games", {0x57, 0x8b, 0x7c, 0x24, 0x08}),
        plain<save_again>(0x4a21a0, "save again", {0xa1, 0x00, 0x8d, 0x56, 0x00}),
        plain<fill_sound_options>(0x4a1170, "fill sound options", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        plain<open_options_screen>(0x4a24a0, "open screen of the options", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<end_options_screen>(0x4a2480, "end of the options", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<on_options_screen_event>(0x4a2670, "events of the screen of the options", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
        // Headquarters
        plain<fill_extension>(0x4a2a10, "fill extension of headquarters", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_syndicate>(0x4a36d0, "fill syndicate", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<fill_headquarters>(0x4a3f70, "fill headquarters", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_guards>(0x4a48b0, "fill guards", {0x53, 0x56, 0x8b, 0x74, 0x24}),
        plain<fill_rival_annoyances>(0x4b5ac0, "fill annoyances", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_rival_annoyances>(0x4b63f0, "open annoyances", {0x8b, 0x44, 0x24, 0x04, 0x50}),
        // Town
        plain<open_town_screen>(0x4a90a0, "open screen of the town", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<end_town_screen>(0x4a9080, "end of the town", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<show_building_page>(0x4a9320, "show page about a building", {0x53, 0x56, 0x8b, 0x74, 0x24}),
        plain<fill_town_balance>(0x4a5bb0, "fill balance of the town", {0x83, 0xec, 0x78, 0xa1, 0x70}),
        plain<fill_character>(0x4a6990, "fill character", {0x83, 0xec, 0x60, 0xa1, 0x70}),
        plain<show_talent>(0x4a6680, "show talent", {0x53, 0x8b, 0x5c, 0x24, 0x10}),
        plain<show_medals>(0x4a6750, "show medals", {0x81, 0xec, 0x68, 0x01, 0x00}),
        plain<fill_town_information>(0x4a6c20, "fill information about the town", {0x81, 0xec, 0x30, 0x01, 0x00}),
        plain<fill_town_aims>(0x4a7c30, "fill aims", {0x83, 0xec, 0x0c, 0xa1, 0x70}),
        plain<fill_town_administration>(0x4aa340, "fill administration", {0x8b, 0x0d, 0x0c, 0xba, 0x57}),
        plain<fill_town_police>(0x4aa690, "fill police", {0x8b, 0x44, 0x24, 0x04, 0x50}),
        plain<fill_construct_building>(0x4a5420, "fill page to build", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<show_neighbours>(0x4a53e0, "show neighbours", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<fill_rent_building>(0x4a7180, "fill page to rent", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<end_rent_building>(0x4a6f80, "end of page to rent", {0x8b, 0x0d, 0x88, 0xd2, 0x57}),
        plain<fill_town_advertising>(0x4a81f0, "fill advertising", {0x83, 0xec, 0x20, 0x53, 0x56}),
        plain<sort_ingredients>(0x4a8030, "sort ingredients", {0x8b, 0x4c, 0x24, 0x08, 0x81}),
        plain<advertised_ingredient>(0x4a8450, "advertised ingredient", {0x8b, 0x44, 0x24, 0x04, 0x85}),
        // Statistics
        plain<open_statistics_screen>(0x4b5110, "open screen of the statistics", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<end_statistics_screen>(0x4b50f0, "end of the statistics", {0xa1, 0x70, 0xc6, 0x57, 0x00}),
        plain<fill_balance>(0x4ab970, "fill balance", {0xa1, 0x54, 0x93, 0x56, 0x00}),
        plain<fill_branches>(0x4ad9a0, "fill statistics of restaurants", {0x83, 0xec, 0x44, 0x53, 0x56}),
        plain<end_branches>(0x4ac440, "end of statistics of restaurants", {0xa1, 0x38, 0xd6, 0x57, 0x00}),
        plain<fill_companies>(0x4b0090, "fill statistics of companies", {0x8b, 0x0d, 0x70, 0xc6, 0x57}),
        plain<end_companies>(0x4b0000, "end of statistics of companies", {0xa1, 0x84, 0xd6, 0x57, 0x00}),
        plain<fill_staff_statistics>(0x4b2240, "fill statistics of staff", {0x83, 0xec, 0x24, 0x53, 0x55}),
        plain<end_staff_statistics>(0x4b0d20, "end of statistics of staff", {0xa1, 0x90, 0xd6, 0x57, 0x00}),
        plain<show_employee>(0x4b1a50, "show employee", {0x83, 0xec, 0x34, 0x8b, 0x44}),
        plain<show_shifts>(0x4b1f40, "show shifts", {0x8b, 0x44, 0x24, 0x10, 0x8b}),
        plain<fill_recipe_statistics>(0x4b3fb0, "fill statistics of recipes", {0x83, 0xec, 0x20, 0x53, 0x55}),
        plain<end_recipe_statistics>(0x4b3d20, "end of statistics of recipes", {0xa1, 0xa0, 0xd6, 0x57, 0x00}),
        // Glossary
        plain<fill_glossary_buildings>(0x4aeac0, "fill glossary of buildings", {0x53, 0x56, 0x57, 0x8b, 0x7c}),
        plain<fill_glossary_houses>(0x4aef90, "fill glossary of houses", {0x83, 0xec, 0x0c, 0x8d, 0x44}),
        plain<fill_glossary_icons>(0x4af370, "fill glossary of signs", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        plain<fill_glossary_persons>(0x4afd10, "fill glossary of people", {0x83, 0xec, 0x0c, 0x8d, 0x44}),
        // What the statistics show, in saved games
        loads<load_balance>(0x4aa6c0, "load balance", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        saves<save_balance>(0x4aa700, "save balance", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        loads<load_branches>(0x4ac3c0, "load branches", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        saves<save_branches>(0x4ac400, "save branches", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        loads<load_staff_statistics>(0x4b0d40, "load staff statistics", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        saves<save_staff_statistics>(0x4b0d60, "save staff statistics", {0x8b, 0x4c, 0x24, 0x04, 0x6a}),
        loads<load_recipe_statistics>(0x4b3ca0, "load recipe statistics", {0x56, 0x8b, 0x74, 0x24, 0x08}),
        saves<save_recipe_statistics>(0x4b3ce0, "save recipe statistics", {0x56, 0x8b, 0x74, 0x24, 0x08}),
    };
    return all;
}
} // namespace

std::span<const Replacement> town_view_functions() { return functions(); }
void connect_town_views() {
    set_town_view_ports(g_ports);
    set_town_view_state(state());
}
void install_town_views() { install(functions()); }
} // namespace pc2::port
