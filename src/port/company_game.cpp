// The game object: what happens every hour, saved games, and houses that are given up.
#include <cstring>
#include "port/bind.h"
#include "port/company.h"
#include "port/guest_io.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/host.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kWindows = 0x57c5e0, kStatusWindow = 0x57c5f4, kSound = 0x57ba0c, kIsoEngine = 0x57c5cc, kProgramWindow = 0x57c5d0;
constexpr addr kSaveVersion = 0x57c668, kSettings = 0x57bb20, kShownRecipe = 0x57cda0, kSprintf = 0x54dd83;
constexpr uint32_t kMainWindow = 0x25c, kInfoWindow = 0x264, kMapWindow = 0x2dac, kNews = 0x304;      // in the game
constexpr uint32_t kPlayersThread = 0x10, kPlayersPlan = 0x38, kWindowsThread = 0x830c;                 // in the computer players and the windows
// The windows of the start and options menus, whose choices are part of a saved game.
constexpr addr kSavePage[] = {0x499590, 0x498130, 0x49ad00, 0x49b490, 0x4b3ce0, 0x4aa700, 0x4ac400, 0x4b0d60, 0x4919d0, 0x492250, 0x4900c0, 0x4c0d60};
constexpr addr kLoadPage[] = {0x499570, 0x498100, 0x49acd0, 0x49b460, 0x4b3ca0, 0x4aa6c0, 0x4ac3c0, 0x4b0d40, 0x4919b0, 0x492230, 0x4900a0, 0x4c0d40};
// Functions of Windows, called through the program's table of imports.
namespace windows { constexpr addr LoadCursorA = 0x55c278, SetClassLongA = 0x55c254, PostMessageA = 0x55c264, Sleep = 0x55c08c, GetLocalTime = 0x55c05c, GetDateFormatA = 0x55c0ac,
    GetTimeFormatA = 0x55c060, GetFileAttributesA = 0x55c064, SetFileAttributesA = 0x55c058; }
template <class... A> uint32_t import(addr entry, A... args) { return thiscall(ref<addr>(entry), 0, {uint32_t(args)...}); }

addr at(const void* p) { return to_guest(p); }
addr stream_of(sim::Reader& r) { return static_cast<FileReader&>(r).stream(); }
addr stream_of(sim::Writer& w) { return static_cast<FileWriter&>(w).stream(); }
bool has_failed(addr stream) { return ref<uint8_t>(stream + ref<uint32_t>(ref<addr>(stream) + 4) + 8) & 6; }    // failbit or badbit
void delete_object(addr o) { thiscall(ref<addr>(ref<addr>(o)), o, {1}); }
void delete_stream(addr stream) { delete_object(stream + ref<uint32_t>(ref<addr>(stream) + 4)); }
addr window(addr number) { return thiscall(0x528040, ref<addr>(kWindows), {number, 0}); }

struct Ports final : sim::GamePorts {
    sim::Game& game() { return sim::game(); }
    addr game_at() { return at(&game()); }
    addr players() { return at(game().computer_players().get()); }

    void send(uint32_t to, uint32_t message) { if (const addr w = game().field<addr>(to)) thiscall(0x5301c0, w, {message, 0x23, 0}); }
    void notify(Notice n) override {
        switch (n) {
        case Notice::HourPassed:
            send(kInfoWindow, 0xfffe79c5);
            send(kMainWindow, 0xfffe79c5);
            break;
        case Notice::DayPassed: send(kInfoWindow, 0xfffe79c4); break;
        case Notice::PersonGone: send(kMainWindow, 0xfffe79dc); break;
        case Notice::RestaurantGone: send(kMainWindow, 0xfffe7962); break;
        case Notice::WarehouseGone: send(kMainWindow, 0xfffe79d7); break;
        }
    }
    void destroy(sim::Object* o) override { if (o) delete_object(at(o)); }

    Thread thread() override {
        const uint32_t me = sim::host().thread_id();
        return me == ref<uint32_t>(players() + kPlayersThread) ? Thread::ComputerPlayers : me == ref<uint32_t>(ref<addr>(kWindows) + kWindowsThread) ? Thread::Windows : Thread::Figures;
    }
    void sleep(uint32_t ms) override { import(windows::Sleep, ms); }
    bool computer_players_plan() override { return *ptr<volatile int32_t>(players() + kPlayersPlan) != 0; }
    void stop_computer_players() override { thiscall(0x4f7020, players()); }
    void wake_computer_players() override { thiscall(0x4f7080, players()); }
    void show_clock() override { thiscall(0x488a10, game_at(), {0}); }
    void restart_figures() override { thiscall(0x4ead50, ref<addr>(kIsoEngine)); }

    void move_people(int32_t phase) override { thiscall(0x40b900, game_at(), {uint32_t(phase)}); }
    void move_cars() override { thiscall(0x40bab0, game_at()); }
    void play_sounds_of(int32_t hour, int32_t minute) override { thiscall(0x548780, ref<addr>(kSound), {uint32_t(hour), uint32_t(minute)}); }
    void pass_hour(sim::City& c, int32_t hour) override { thiscall(0x4d8d50, at(&c), {uint32_t(hour)}); }
    void pass_hour(sim::Player& p, int32_t hour, int32_t quarter, int32_t year) override { thiscall(0x50efe0, at(&p), {uint32_t(hour), uint32_t(quarter), uint32_t(year)}); }
    void pass_day(sim::City& c, bool year_ends) override { thiscall(0x4da480, at(&c), {year_ends}); }
    void computer_players_hour() override { thiscall(0x4fc560, players()); }
    bool is_away(sim::Person& p) override { return thiscall(0x50dbd0, at(&p)); }
    bool is_finished(sim::Person& p) override { return thiscall(0x50abc0, at(&p)); }
    void strike_off(sim::City& c, sim::Person& p) override { thiscall(0x4dd050, at(&c), {at(&p)}); }
    sim::Restaurant* best_restaurant(sim::City& c, int32_t group) override { return ptr<sim::Restaurant>(thiscall(0x4d8140, at(&c), {uint32_t(group)})); }
    void visit(sim::Person& p, sim::Building& b) override { thiscall(0x507e20, at(&p), {uint32_t(sim::Errand::Visit), at(&b)}); }
    void celebrity_visits_user(sim::Restaurant& r) override {
        constexpr uint32_t kAny = uint32_t(-1);
        const StackMemory text(256);
        call(kSprintf, {text.at(), ref<addr>(0x5825d8), at(r.name())});
        call(0x54a980, {game_at() + kNews, kAny, 0, 4, 1, at(r.building().get()), ref<addr>(0x582a6c), text.at()});
        for (const uint32_t mission : {0x07u, 0x12u}) thiscall(0x503250, at(&game().missions()), {mission, kAny});
    }

    void choose_music() override { thiscall(0x547e70, ref<addr>(kSound)); }
    void show_restaurant(sim::Restaurant& r) override { thiscall(0x488de0, game_at(), {at(&r)}); }
    void show_city() override { thiscall(0x4850a0, game_at(), {sim::Game::CityView, 0}); }
    void close_info_window() override { thiscall(0x482880, game_at()); }
    void open_page() override { thiscall(0x523d60, ref<addr>(kWindows), {thiscall(0x484650, game_at(), {1})}); }
    void redraw_house(sim::City& c, sim::Building& b) override { thiscall(0x4dc720, at(&c), {at(&b), uint32_t(-1)}); }
    void redraw_small_map() override { thiscall(0x48b600, game_at()); }

    int32_t& save_version() override { return ref<int32_t>(kSaveVersion); }
    void* settings() override { return ptr(kSettings); }
    int32_t position(sim::Reader& r) override { return int32_t(thiscall(0x54d2dc, stream_of(r))); }
    int32_t position(sim::Writer& w) override { return int32_t(thiscall(0x54d272, stream_of(w))); }
    void go_to(sim::Writer& w, int32_t position) override { thiscall(0x54d20a, stream_of(w), {uint32_t(position)}); }
    bool has_failed(sim::Reader& r) override { return port::has_failed(stream_of(r)); }
    void show_progress(int32_t percent) override {
        thiscall(0x52fd70, ref<addr>(kStatusWindow), {0x3f7, uint32_t(percent), 0});
        thiscall(0x525a10, ref<addr>(kWindows), {0});                           // messages and drawing
    }
    void save_pages(sim::Writer& w) override { for (const addr f : kSavePage) call(f, {stream_of(w)}); }
    void load_pages(sim::Reader& r) override { for (const addr f : kLoadPage) call(f, {stream_of(r)}); }
    void save_clock(sim::Writer& w) override { thiscall(0x4dd4f0, at(game().clock_object().get()), {stream_of(w)}); }
    void load_clock(sim::Reader& r) override { thiscall(0x4dd590, at(game().clock_object().get()), {stream_of(r)}); }
    void save_news(sim::Writer& w) override { thiscall(0x54b1b0, game_at() + kNews, {stream_of(w)}); }
    void load_news(sim::Reader& r) override { thiscall(0x54b230, game_at() + kNews, {stream_of(r)}); }
    void clear_news() override { thiscall(0x54ad80, game_at() + kNews); }
    void save(sim::City& c, sim::Writer& w) override { thiscall(0x4d7090, at(&c), {stream_of(w)}); }
    void save(sim::Person& p, sim::Writer& w) override { thiscall(0x5053d0, at(&p), {stream_of(w)}); }
    void save(sim::Player& p, sim::Writer& w) override { thiscall(0x50ea90, at(&p), {stream_of(w)}); }
    void save_computer_players(sim::Writer& w) override { thiscall(0x4f6e20, players(), {stream_of(w)}); }
    template <class T> T* construct(addr constructor, uint32_t bytes, sim::Reader& r) { return ptr<T>(thiscall(constructor, at(sim::host().allocate(bytes)), {stream_of(r)})); }
    sim::City* load_city(sim::Reader& r) override { return construct<sim::City>(0x4d4800, 0x1158, r); }
    sim::Person* load_person(sim::Reader& r) override { return construct<sim::Person>(0x5049a0, sim::Person::kBytes, r); }
    sim::Player* load_player(sim::Reader& r) override { return construct<sim::Player>(0x50e8e0, 0xb0, r); }
    void load_computer_players(sim::Reader& r) override { thiscall(0x4f6dd0, players(), {stream_of(r)}); }
    void finish_computer_players() override { thiscall(0x4f6fb0, players()); }
    void finish_visitors(sim::City& c) override { thiscall(0x4dd090, at(&c)); }
    void show_labels() override { thiscall(0x48cb30, game_at()); }
    bool clear_labels() override {
        constexpr uint32_t kMap = 99'999;                                       // number of the element that shows the map; all others are labels
        const addr w = window(game().field<uint32_t>(kMapWindow));
        if (!w) return true;
        const StackMemory number(4);
        for (int32_t i = int32_t(thiscall(0x5312e0, w)) - 1; i >= 0; --i) {
            thiscall(0x5312f0, w, {uint32_t(i), number.at()});
            if (const uint32_t n = ref<uint32_t>(number.at()); n != kMap) thiscall(0x5311a0, w, {n});
        }
        const addr map = thiscall(0x531cf0, w, {kMap});
        if (!map) return false;
        thiscall(0x521380, map);
        ref<int32_t>(w + 0xe0) = 1;
        return true;
    }
    void show_tasks() override { thiscall(0x482f40, game_at(), {1}); }
    void close_tasks() override { thiscall(0x4830e0, game_at()); }
    void load_sounds() override { thiscall(0x5476f0, ref<addr>(kSound)); }
    sim::Ptr<sim::Recipe>& shown_recipe() override { return ref<sim::Ptr<sim::Recipe>>(kShownRecipe); }

    void show_waiting(bool on) override {
        constexpr uint32_t kArrow = 0x7f00, kHourglass = 0x7f02, kCursorOfClass = uint32_t(-12), kCursorChanged = 0x400;
        const uint32_t cursor = import(windows::LoadCursorA, 0, on ? kHourglass : kArrow);
        import(windows::SetClassLongA, ref<uint32_t>(kProgramWindow), kCursorOfClass, cursor);
        import(windows::PostMessageA, ref<uint32_t>(kProgramWindow), kCursorChanged, 0, cursor);
    }
    void write_now(char* text, void* system_time) override {
        constexpr uint32_t kUserLocale = 0x800, kShortDate = 1, kNoSeconds = 2, kBytes = 64;
        const StackMemory memory(kBytes * 3);
        const addr date = memory.at(), time = memory.at(kBytes), both = memory.at(2 * kBytes);
        if (text) {
            import(windows::GetDateFormatA, kUserLocale, kShortDate, 0, 0, date, kBytes);
            import(windows::GetTimeFormatA, kUserLocale, kNoSeconds, 0, 0, time, kBytes);
            call(kSprintf, {both, 0x5681b4, date, time});
            std::strcpy(text, ptr<char>(both));
        }
        import(windows::GetLocalTime, date);
        std::memcpy(system_time, ptr(date), 16);
    }
    sim::Writer* create_save(bool automatic, int32_t number) override {
        constexpr uint32_t kStreamBytes = 0x58, kBinaryOut = 0x82, kReadOnly = 1;
        const StackMemory path(64);
        call(kSprintf, {path.at(), automatic ? 0x5681c0u : 0x568198u, uint32_t(number)});
        const auto open = [&] { return thiscall(0x54d140, at(sim::host().allocate(kStreamBytes)), {path.at(), kBinaryOut, ref<uint32_t>(0x55cc38), 1}); };
        addr stream = open();
        if (port::has_failed(stream)) {
            if (const uint32_t attributes = import(windows::GetFileAttributesA, path.at()); attributes & kReadOnly) {
                delete_stream(stream);
                import(windows::SetFileAttributesA, path.at(), attributes & ~kReadOnly);
                stream = open();
            }
        }
        if (!port::has_failed(stream)) return new FileWriter(stream);
        delete_stream(stream);
        return nullptr;
    }
    bool close(sim::Writer* out) override {
        auto* const file = static_cast<FileWriter*>(out);
        const bool good = !port::has_failed(file->stream());
        delete_stream(file->stream());
        delete file;
        return good;
    }
} g_ports;

sim::Game& game(const Call& c) { return ref<sim::Game>(c.r.ecx); }
void step(Call& c) { game(c).step(ref<int32_t>(0x57c68c)); }
void save(Call& c) { FileWriter out(c.args[0]); game(c).save(out); }
void load(Call& c) {
    // What the player is told when it goes wrong, by LoadStage.
    constexpr addr kMessages[] = {0x5682e4, 0x5682d0, 0x5682c4, 0x5682a0, 0x568284, 0x568264, 0x568248, 0x568240, 0x568220, 0x568204, 0x5681dc};
    FileReader in(c.args[0]);
    sim::Game::LoadStage reached{};
    c.r.eax = game(c).load(in, reached);
    ref<addr>(c.args[1]) = kMessages[int(reached)];
}
void save_planes(Call& c) { FileWriter out(c.args[0]); game(c).save_planes(out); }
void load_planes(Call& c) { FileReader in(c.args[0]); game(c).load_planes(in); }
void ask_to_wait(Call& c) { ref<sim::Restaurant>(c.args[0]).request_change(sim::Restaurant::Hold); }

constexpr Replacement kFunctions[] = {
    native<&sim::Game::count_companies>(0x482720, "companies in the game", {0x33, 0xc0, 0x81, 0xc1, 0x00}, false),
    native<&sim::Game::user_company>(0x482820, "company of the user", {0x8b, 0x81, 0xf0, 0x02, 0x00}, false),
    native<&sim::Game::end_hour>(0x486590, "end of an hour", {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Game::end_day>(0x4867e0, "end of a day", {0x51, 0x55, 0x8b, 0xe9, 0x56}),
    native<&sim::Game::count_people>(0x486910, "count people", {0x51, 0x55, 0x8b, 0x69, 0x50}),
    native<&sim::Game::send_celebrities>(0x486960, "send celebrities", {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Game::count_people_present>(0x486b80, "count people present", {0x51, 0x55, 0x8b, 0x69, 0x50}),
    native<&sim::Game::lock>(0x486be0, "lock game", {0x51, 0x53, 0x56, 0x57, 0x8b}),
    native<&sim::Game::unlock>(0x486e00, "unlock game", {0xc7, 0x81, 0x58, 0x02, 0x00}),
    native<&sim::Game::restaurants_in>(0x486e20, "restaurants in a city", {0x8b, 0x44, 0x24, 0x08, 0x83}),
    native<&sim::Game::next_company>(0x486e60, "next company", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::Game::previous_company>(0x486ec0, "previous company", {0x8b, 0x44, 0x24, 0x04, 0x53}),
    {0x486f20, "restaurant waits", {0x8b, 0x4c, 0x24, 0x04, 0x6a}, ask_to_wait, 4, true},
    native<&sim::Game::remove_restaurant>(0x486f30, "remove restaurant from game", {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&sim::Game::remove_warehouse>(0x4871a0, "remove warehouse from game", {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&sim::Game::stop_planes>(0x4872b0, "stop planes", {0xa1, 0xcc, 0xc5, 0x57, 0x00}),
    native<&sim::Game::clear>(0x487310, "clear game", {0x51, 0x53, 0x56, 0x8b, 0xf1}),
    native<&sim::Game::save_to>(0x487520, "save game to file", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    {0x487940, "save planes", {0x83, 0xec, 0x0c, 0xa1, 0xcc}, save_planes, 4, true},
    {0x487a30, "load planes", {0x55, 0x8b, 0xec, 0x83, 0xe4}, load_planes, 4, true},
    {0x487b50, "save game", {0x83, 0xec, 0x34, 0x53, 0x55}, save, 4, true},
    {0x488110, "load game", {0x64, 0xa1, 0x00, 0x00, 0x00}, load, 8, true},
    native<&sim::Game::ingredients_of>(0x488b30, "ingredients of a kind", {0x6a, 0xff, 0x68, 0xcb, 0x82}),
    native<&sim::Game::number_of>(0x488bc0, "number of a company", {0x8b, 0x54, 0x24, 0x04, 0x33}),
    native<&sim::Game::company_or_none>(0x488be0, "company by number", {0x8b, 0x44, 0x24, 0x04, 0x85}, false),
    {0x488c00, "step of the figures", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, step, 0, true},
    native<&sim::Game::pause>(0x488cc0, "pause", {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&sim::Game::resume>(0x488d20, "resume", {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&sim::Game::three_hours>(0x488d90, "part of the day", {0x8b, 0x81, 0x94, 0x00, 0x00}, false),
};
} // namespace

std::span<const Replacement> game_functions() { return kFunctions; }
void install_game_ports() { sim::set_game_ports(g_ports); }
} // namespace pc2::port
