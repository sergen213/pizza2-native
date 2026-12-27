// Services of the original program: its files, timers and texts.
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/program_content.h"
#include "port/recipes.h"
#include "port/system.h"
#include "sim/archives.h"
#include "sim/host.h"
#include "sim/texts.h"
#include "sim/timers.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
uint32_t (*game_ms)() = [] { return uint32_t(game::game_time_ns() / 1'000'000); };
void (*wait_game_ms)(uint32_t, uint32_t) = [](uint32_t event, uint32_t ms) { game::wait_game_time(event, ms); };
namespace {
constexpr addr kTexts = 0x580ad0, kTimerThread = 0x4039c0;
// imports
constexpr addr kCreateFile = 0x55c098, kCreateEvent = 0x55c09c, kSetFilePointer = 0x55c0a4, kCloseHandle = 0x55c0a8, kSetEvent = 0x55c094, kSleep = 0x55c08c;
constexpr uint32_t kFailed = uint32_t(-1);
template <class T> uint32_t at(T& object) { return to_guest(&object); }
uint32_t text_at(const char* text) { return to_guest(std::strcpy(&scratch<char>(), text)); }

struct ArchiveAdapter final : sim::ArchivePorts {
    uint32_t open(const char* path) override { return call(0x54dfe0, {text_at(path), to_guest(std::strcpy(&scratch<char>(kScratchBytes - 4), "rb"))}); }
    void close(uint32_t file) override { call(0x54dee4, {file}); }
    void seek(uint32_t file, uint32_t position) override { call(0x54ede0, {file, position, 0}); }
    uint32_t size(uint32_t file) override {
        call(0x54ede0, {file, 0, 2});
        const uint32_t bytes = call(0x54ec5d, {file});
        seek(file, 0);
        return bytes;
    }
    uint32_t read(void* to, uint32_t bytes, uint32_t file) override {
        const bool reachable = reinterpret_cast<uintptr_t>(to) < kArenaEnd;
        const uint32_t got = call(0x54e978, {to_guest(reachable ? to : &scratch<uint8_t>()), 1, bytes, file});
        if (!reachable) std::memcpy(to, &scratch<uint8_t>(), got);
        return got;
    }
    int32_t read_character(uint32_t file) override { return int32_t(call(0x54e1f0, {file})); }
    const uint8_t* resource(const char* name) override {
        constexpr std::string_view kOnlyOne = "SpriteResource";
        return name == kOnlyOne ? ptr<uint8_t>(archive_in_program()) : nullptr;
    }
    uint32_t open_handle(const char* path) override { return system_call(kCreateFile, {text_at(path), 0x80000000, 1, 0, 3, 0x80, 0}); } // for reading, shared
    bool seek_handle(uint32_t handle, uint32_t position) override { return system_call(kSetFilePointer, {handle, position, 0, 0}) != kFailed; }
    void close_handle(uint32_t handle) override { system_call(kCloseHandle, {handle}); }
} g_archives;

struct TimerAdapter final : sim::TimerPorts {
    uint32_t create_event() override { return system_call(kCreateEvent, {0, 0, 0, text_at("TimerClassHandle")}); }
    void set_event(uint32_t event) override { system_call(kSetEvent, {event}); }
    void close_event(uint32_t event) override { system_call(kCloseHandle, {event}); }
    void start_thread(sim::Timers& t) override { guest::call(0x54f167, {kTimerThread, 0, at(t)}); }
    uint32_t game_ms() override { return port::game_ms(); }
    void wait_game_ms(uint32_t event, uint32_t ms) override { port::wait_game_ms(event, ms); }
    uint32_t real_ms() override { return win32::now_ms(); }
    void nap() override { system_call(kSleep, {2}); }
    bool call(uint32_t function, uint32_t argument) override { return guest::call(function, {argument}); }
} g_timers;

sim::Archives& archives(const Call& c) { return ref<sim::Archives>(c.r.ecx); }
sim::Timers& timers(const Call& c) { return ref<sim::Timers>(c.r.ecx); }
sim::ListEntry& entry(const Call& c) { return ref<sim::ListEntry>(c.r.ecx); }

constexpr Replacement kFunctions[] = {
    {0x401280, "create lock", {0x53, 0x8b, 0xd9, 0x55, 0x56}, [](Call& c) {
        auto& l = ref<sim::Lock>(c.r.ecx);
        if (c.args[0]) l.create(ptr<char>(c.args[0]));
        else l.create();
        c.r.eax = c.r.ecx;
    }, 4, true},
    native<&sim::Lock::destroy>(0x401300, "destroy lock", {0xc7, 0x01, 0xe8, 0xc2, 0x55}),
    {0x401970, "create archives", {0x53, 0x55, 0x8b, 0xe9, 0x56}, [](Call& c) { archives(c).create(); c.r.eax = c.r.ecx; }, 0, true},
    native<&sim::Archives::destroy>     (0x401a20, "destroy archives",       {0x6a, 0xff, 0x68, 0x2e, 0x7c}),
    native<&sim::Archives::add_file>    (0x401af0, "add archive",            {0x83, 0xec, 0x70, 0x53, 0x55}),
    native<&sim::Archives::add_resource>(0x401cf0, "add archive in program", {0x83, 0xec, 0x74, 0x53, 0x55}),
    native<&sim::Archives::first>       (0x401f60, "first file of archives", {0x8b, 0x44, 0x24, 0x04, 0x50}),
    native<&sim::Archives::next>        (0x401f90, "next file of archives",  {0x8b, 0x54, 0x24, 0x04, 0x53}),
    {0x402290, "open file", {0x81, 0xec, 0x14, 0x02, 0x00}, [](Call& c) { c.r.eax = to_guest(archives(c).open(ptr<char>(c.args[0]))); }, 8, true},
    native<&sim::Archives::open_handle>(0x4025e0, "open film",  {0x81, 0xec, 0x10, 0x02, 0x00}),
    native<&sim::Archives::read>       (0x402750, "read file",  {0x51, 0x53, 0x55, 0x56, 0x8b}),
    native<&sim::Archives::read_line>  (0x402840, "read line",  {0x51, 0x53, 0x55, 0x8b, 0xd9}),
    native<&sim::Archives::close>      (0x402990, "close file", {0x56, 0x8d, 0xb1, 0x88, 0x16}),
    {0x4029d0, "size of file", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { c.r.eax = ref<sim::OpenFile>(c.args[0]).bytes; }, 4, false},
    native<&sim::Archives::set_directory>(0x4029e0, "set directory", {0x8b, 0x44, 0x24, 0x08, 0x53}),
    native<&sim::Archives::type>         (0x402ad0, "type of file",  {0x81, 0xec, 0x04, 0x01, 0x00}),
    {0x402b80, "full name of file", {0x53, 0x55, 0x8b, 0x6c, 0x24}, [](Call& c) {
        archives(c).full_name(ptr<char>(c.args[0]), ref<char[sim::Archives::kPathBytes]>(c.args[1]));
    }, 8, true},
    {0x403300, "create list entry", {0x8b, 0x44, 0x24, 0x08, 0x8b}, [](Call& c) {
        entry(c).create(ptr<char>(c.args[0]), c.args[1], c.args[2]);
        c.r.eax = c.r.ecx;
    }, 12, true},
    {0x403370, "create list entry", {0x8b, 0x44, 0x24, 0x08, 0x8b}, [](Call& c) {
        entry(c).create(ptr<char>(c.args[0]), c.args[1], 0);
        c.r.eax = c.r.ecx;
    }, 8, true},
    {0x4033c0, "second text of entry", {0x53, 0x8b, 0xd9, 0x56, 0x57}, [](Call& c) { sim::ListEntry::set(entry(c).second, ptr<char>(c.args[0])); }, 4, true},
    {0x403420, "third text of entry",  {0x53, 0x8b, 0xd9, 0x56, 0x57}, [](Call& c) { sim::ListEntry::set(entry(c).third, ptr<char>(c.args[0])); }, 4, true},
    native<&sim::ListEntry::destroy>(0x403480, "destroy list entry", {0x56, 0x8b, 0xf1, 0x8b, 0x46}),
    {0x4034b0, "random below",         {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) { c.r.eax = sim::random().below(c.args[0]); }, 0, false},
    {0x403880, "compare names", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) {
        c.r.eax = uint32_t(sim::compare_names(ptr<char>(ref<addr>(c.args[0])), ptr<char>(ref<addr>(c.args[1]))));
    }, 0, true},
    {0x4039c0, "thread of the timers", {0x8b, 0x4c, 0x24, 0x04, 0x85}, [](Call& c) { if (c.args[0]) ref<sim::Timers>(c.args[0]).run(); }, 0, true},
    {0x4039d0, "create timers",        {0x53, 0x55, 0x8b, 0xd9, 0x56}, [](Call& c) { timers(c).create(); c.r.eax = c.r.ecx; }, 0, true},
    native<&sim::Timers::destroy>(0x403a60, "destroy timers", {0x53, 0x55, 0x8b, 0x2d, 0x94}),
    native<&sim::Timers::add>    (0x403ac0, "add timer",      {0x53, 0x8b, 0x5c, 0x24, 0x0c}),
    native<&sim::Timers::fire>   (0x403b60, "fire timer",     {0x8b, 0x44, 0x24, 0x04, 0x56}),
    native<&sim::Timers::find>   (0x403b90, "find timer",     {0x8b, 0x41, 0x0c, 0x85, 0xc0}, false),
    {0x403bb0, "remove timer", {0x8b, 0x41, 0x0c, 0x85, 0xc0}, [](Call& c) { c.r.eax = timers(c).remove(int32_t(c.args[0])); }, 4, true},
    {0x403be0, "remove timer", {0x56, 0x8b, 0xf1, 0x57, 0x8d}, [](Call& c) { c.r.eax = timers(c).remove(ptr<sim::Timer>(c.args[0])); }, 4, true},
    native<&sim::Timers::run>(0x403c50, "timer thread", {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    {0x514660, "index of text", {0x8b, 0x15, 0xd0, 0x0a, 0x58}, [](Call& c) {
        c.r.eax = uint32_t(ref<sim::Texts>(kTexts).index_of(ptr<char>(c.args[0])));
    }, 0, true},
    {0x514690, "copy texts", {0x8b, 0x44, 0x24, 0x08, 0x50}, [](Call& c) {
        ref<sim::Texts>(kTexts).copy_from(ptr<char>(c.args[1]), ptr<sim::Ptr<const char>>(c.args[0]), int32_t(c.args[2]));
    }, 0, true},
};
} // namespace
std::span<const Replacement> system_functions() { return kFunctions; }
void set_system_ports() {
    sim::set_archive_ports(g_archives);
    sim::set_timer_ports(g_timers);
}
} // namespace pc2::port
