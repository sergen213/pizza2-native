// The game object: what happens every hour, saved games, and houses that are given up.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include "port/bind.h"
#include "port/company.h"
#include "port/guest_io.h"
#include "port/system.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/host.h"
#include "sim/program.h"
#include "sim/restaurant.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kProgramWindow = 0x57c5d0, kSaveVersion = 0x57c668, kStartYear = 0x57dfbc, kShownRecipe = 0x57cda0;
// Functions of Windows, called through the program's table of imports.
namespace windows { constexpr addr LoadCursorA = 0x55c278, SetClassLongA = 0x55c254, PostMessageA = 0x55c264, Sleep = 0x55c08c, GetLocalTime = 0x55c05c,
    GetDateFormatA = 0x55c0ac,
    GetTimeFormatA = 0x55c060, GetFileAttributesA = 0x55c064, SetFileAttributesA = 0x55c058; }
template <class... A> uint32_t import(SystemFunction f, A... args) { return system_call(f, {uint32_t(args)...}); }

addr at(const void* p) { return to_guest(p); }
// The original's file streams belong to its C++ library.
addr stream_of(sim::Reader& r) { return static_cast<FileReader&>(r).stream(); }
addr stream_of(sim::Writer& w) { return static_cast<FileWriter&>(w).stream(); }
bool has_failed(addr stream) { return ref<uint8_t>(stream + ref<uint32_t>(ref<addr>(stream) + 4) + 8) & 6; }    // failbit or badbit
void delete_stream(addr stream) { sim::host().destroy(ptr(stream + ref<uint32_t>(ref<addr>(stream) + 4))); }

struct Ports final : sim::GamePorts {
    void sleep(uint32_t ms) override { import(windows::Sleep, ms); }
    int32_t& save_version() override { return ref<int32_t>(kSaveVersion); }
    uint32_t& start_year() override { return ref<uint32_t>(kStartYear); }
    int32_t position(sim::Reader& r) override { return int32_t(thiscall(0x54d2dc, stream_of(r))); }
    int32_t position(sim::Writer& w) override { return int32_t(thiscall(0x54d272, stream_of(w))); }
    void go_to(sim::Writer& w, int32_t position) override { thiscall(0x54d20a, stream_of(w), {uint32_t(position)}); }
    bool has_failed(sim::Reader& r) override { return port::has_failed(stream_of(r)); }
    sim::Ptr<sim::Recipe>& shown_recipe() override { return ref<sim::Ptr<sim::Recipe>>(kShownRecipe); }

    void show_progress(int32_t percent) override { sim::show_loading_progress(percent); }
    void show_waiting(bool on) override {
        constexpr uint32_t kArrow = 0x7f00, kHourglass = 0x7f02, kCursorOfClass = uint32_t(-12), kCursorChanged = 0x400;
        const uint32_t cursor = import(windows::LoadCursorA, 0, on ? kHourglass : kArrow);
        import(windows::SetClassLongA, ref<uint32_t>(kProgramWindow), kCursorOfClass, cursor);
        import(windows::PostMessageA, ref<uint32_t>(kProgramWindow), kCursorChanged, 0, cursor);
    }
    void write_now(char* text, void* system_time) override {
        constexpr uint32_t kUserLocale = 0x800, kShortDate = 1, kNoSeconds = 2, kBytes = 64;
        const StackMemory memory(kBytes * 2);
        const addr date = memory.at(), time = memory.at(kBytes);
        if (text) {
            import(windows::GetDateFormatA, kUserLocale, kShortDate, 0, 0, date, kBytes);
            import(windows::GetTimeFormatA, kUserLocale, kNoSeconds, 0, 0, time, kBytes);
            std::sprintf(text, "auto-%s %s", ptr<char>(date), ptr<char>(time));
        }
        import(windows::GetLocalTime, date);
        std::memcpy(system_time, ptr(date), 16);
    }
    sim::Writer* create_save(bool automatic, int32_t number) override {
        constexpr uint32_t kStreamBytes = 0x58, kBinaryOut = 0x82, kReadOnly = 1;
        const StackMemory path(64);
        std::sprintf(ptr<char>(path.at()), "save\\games\\%s_%03d.piz", automatic ? "auto" : "save", number);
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

// What the player is told when a saved game is damaged, by LoadStage, in memory that original code can read. The original names some in German.
constexpr const char* kStages[] = {"begin", "version conflict", "gamedata", "character", "city", "person", "car", "player", "company", "computer players",
    "wrong file size"};
std::array<addr, std::size(kStages)> g_stages;

sim::Game& game(const Call& c) { return ref<sim::Game>(c.r.ecx); }
void step(Call& c) { game(c).step(ref<int32_t>(0x57c68c)); }
void save(Call& c) { FileWriter out(c.args[0]); game(c).save(out); }
void load(Call& c) { c.r.eax = load_game(game(c), c.args[0], ref<sim::Ptr<const char>>(c.args[1])); }
void save_planes(Call& c) { FileWriter out(c.args[0]); game(c).save_planes(out); }
void load_planes(Call& c) { FileReader in(c.args[0]); game(c).load_planes(in); }
void ask_to_wait(Call& c) { ref<sim::Restaurant>(c.args[0]).request_change(sim::Restaurant::Hold); }

constexpr Replacement kFunctions[] = {
    native<&sim::Game::company_count>       (0x482720, "companies in the game", {0x33, 0xc0, 0x81, 0xc1, 0x00}, false),
    native<&sim::Game::own_player_company>  (0x482820, "company of the user",   {0x8b, 0x81, 0xf0, 0x02, 0x00}, false),
    native<&sim::Game::end_hour>            (0x486590, "end of an hour",        {0x83, 0xec, 0x0c, 0x53, 0x55}),
    native<&sim::Game::end_day>             (0x4867e0, "end of a day",          {0x51, 0x55, 0x8b, 0xe9, 0x56}),
    native<&sim::Game::count_people>        (0x486910, "count people",          {0x51, 0x55, 0x8b, 0x69, 0x50}),
    native<&sim::Game::send_celebrities>    (0x486960, "send celebrities",      {0x81, 0xec, 0x08, 0x01, 0x00}),
    native<&sim::Game::count_people_present>(0x486b80, "count people present",  {0x51, 0x55, 0x8b, 0x69, 0x50}),
    native<&sim::Game::lock>                (0x486be0, "lock game",             {0x51, 0x53, 0x56, 0x57, 0x8b}),
    native<&sim::Game::unlock>              (0x486e00, "unlock game",           {0xc7, 0x81, 0x58, 0x02, 0x00}),
    native<&sim::Game::restaurants_in>      (0x486e20, "restaurants in a city", {0x8b, 0x44, 0x24, 0x08, 0x83}),
    native<&sim::Game::next_company>        (0x486e60, "next company",          {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::Game::previous_company>    (0x486ec0, "previous company",      {0x8b, 0x44, 0x24, 0x04, 0x53}),
    {0x486f20, "restaurant waits", {0x8b, 0x4c, 0x24, 0x04, 0x6a}, ask_to_wait, 4, true},
    native<&sim::Game::remove_restaurant>(0x486f30, "remove restaurant from game", {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&sim::Game::remove_warehouse> (0x4871a0, "remove warehouse from game",  {0x83, 0xec, 0x08, 0x53, 0x8b}),
    native<&sim::Game::stop_planes>      (0x4872b0, "stop planes",                 {0xa1, 0xcc, 0xc5, 0x57, 0x00}),
    native<&sim::Game::clear>            (0x487310, "clear game",                  {0x51, 0x53, 0x56, 0x8b, 0xf1}),
    native<&sim::Game::save_to>          (0x487520, "save game to file",           {0x64, 0xa1, 0x00, 0x00, 0x00}),
    {0x487940, "save planes", {0x83, 0xec, 0x0c, 0xa1, 0xcc}, save_planes, 4, true},
    {0x487a30, "load planes", {0x55, 0x8b, 0xec, 0x83, 0xe4}, load_planes, 4, true},
    {0x487b50, "save game",   {0x83, 0xec, 0x34, 0x53, 0x55}, save, 4, true},
    {0x488110, "load game",   {0x64, 0xa1, 0x00, 0x00, 0x00}, load, 8, true},
    native<&sim::Game::ingredients_of> (0x488b30, "ingredients of a kind", {0x6a, 0xff, 0x68, 0xcb, 0x82}),
    native<&sim::Game::number_of>      (0x488bc0, "number of a company",   {0x8b, 0x54, 0x24, 0x04, 0x33}),
    native<&sim::Game::company_or_none>(0x488be0, "company by number",     {0x8b, 0x44, 0x24, 0x04, 0x85}, false),
    {0x488c00, "step of the figures", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, step, 0, true},
    native<&sim::Game::pause>      (0x488cc0, "pause",           {0x56, 0x8b, 0xf1, 0x57, 0x8b}),
    native<&sim::Game::resume>     (0x488d20, "resume",          {0x56, 0x8b, 0xf1, 0x8b, 0x86}),
    native<&sim::Game::three_hours>(0x488d90, "part of the day", {0x8b, 0x81, 0x94, 0x00, 0x00}, false),
};
} // namespace

bool load_game(sim::Game& g, addr stream, sim::Ptr<const char>& reached) {
    FileReader in(stream);
    sim::Game::LoadStage stage{};
    const bool loaded = g.load(in, stage);
    reached = ptr<char>(g_stages[size_t(stage)]);
    return loaded;
}
std::span<const Replacement> game_functions() { return kFunctions; }
void install_game_ports() {
    std::ranges::transform(kStages, g_stages.begin(), [](const char* s) { return guest::strdup(s); });
    sim::set_game_ports(g_ports);
}
} // namespace pc2::port
