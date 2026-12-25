#include "sim/clock.h"
#include <algorithm>
#include <chrono>
#include <thread>
#include "game/internal.h"
#include "port/internal.h"
#include "port/port.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
// The original's object: a vtable, then the clock. Original code still reads the fields, so they stay at their places.
constexpr uint32_t kFields = 4;
static_assert(offsetof(sim::Clock, year) == 0x04 - kFields && offsetof(sim::Clock, shown_step) == 0x06 - kFields && offsetof(sim::Clock, hour) == 0x07 - kFields &&
              offsetof(sim::Clock, shown_quarter) == 0x08 - kFields && offsetof(sim::Clock, days) == 0x0a - kFields && offsetof(sim::Clock, total_hours) == 0x0c - kFields &&
              offsetof(sim::Clock, step) == 0x10 - kFields && offsetof(sim::Clock, step_ms) == 0x14 - kFields && offsetof(sim::Clock, quarter) == 0x18 - kFields &&
              offsetof(sim::Clock, slot) == 0x19 - kFields && offsetof(sim::Clock, running) == 0x1c - kFields && offsetof(sim::Clock, stop) == 0x20 - kFields &&
              offsetof(sim::Clock, stopped) == 0x24 - kFields && sizeof(sim::Clock) == 0x28 - kFields);
constexpr addr kVtable = 0x55c564, kStartYear = 0x57dfbc, kSaveVersion = 0x57c668, kQuitEvent = 0x57c0d8;
constexpr addr kThread = 0x4dd2d0, kBeginThread = 0x54f167, kPost = 0x528190, kStepDone = 0x488a10, kRead = 0x54cbc1, kWrite = 0x54cc2b; // original code

sim::Clock& clock_at(addr a) { return ref<sim::Clock>(a + kFields); }
sim::Clock& clock_of(const Call& c) { return clock_at(c.r.ecx); }
void nap() { call(ref<addr>(0x55c08c), {10}); }                       // Sleep()

struct GuestBuffer { // the original's streams can only reach guest memory
    addr at;
    explicit GuestBuffer(size_t bytes) : at(alloc(bytes)) {}
    ~GuestBuffer() { guest::free(at); }
    GuestBuffer(const GuestBuffer&) = delete;
};

struct Ports final : sim::ClockPorts {
    uint32_t game_ms() override { return uint32_t(game::game_time_ns() / 1'000'000); }
    uint32_t real_ms() override { return win32::now_ms(); }
    bool wait_game_ms(uint32_t ms) override { return game::wait_game_time(ref<uint32_t>(kQuitEvent), ms); }
    void nap() override { port::nap(); }
    void post(sim::ClockEvent e) override {
        uint32_t message = 0;
        switch (e) {
        case sim::ClockEvent::RealMinute: message = 0xfffe79dd; break;
        case sim::ClockEvent::Hour: message = 0xfffe79de; break;
        case sim::ClockEvent::QuarterHour: message = 0xfffe79f7; break;
        }
        thiscall(kPost, ref<addr>(game::kMenu), {message, 0});
    }
    void step_done() override { if (const addr game = ref<addr>(game::kGame)) thiscall(kStepDone, game, {0}); }
};

void read(sim::Clock& clock, addr stream) {
    const GuestBuffer buffer(sim::kClockBytes);
    thiscall(kRead, stream, {buffer.at, sim::kClockBytes});
    sim::load_clock(clock, std::span<const uint8_t, sim::kClockBytes>(ptr<uint8_t>(buffer.at), sim::kClockBytes));
    if (ref<int32_t>(kSaveVersion) >= sim::kFirstVersionWithStartYear) thiscall(kRead, stream, {kStartYear, sim::kStartYearBytes});
    else ref<uint32_t>(kStartYear) = sim::kDefaultStartYear;
}

void destroy(Call& c) {
    sim::Clock& clock = clock_of(c);
    clock.request_stop();
    for (int i = 0; i < 400 && !clock.has_stopped(); ++i) nap();
}
void run(Call& c) { Ports ports; sim::run_clock(clock_of(c), ports); }
void reset(Call& c) { clock_of(c).reset(ref<uint32_t>(kStartYear)); }
void resume(Call& c) { clock_of(c).resume(); }
void pause(Call& c) { clock_of(c).pause(); }
void load(Call& c) { read(clock_of(c), c.args[0]); }
void save(Call& c) {
    const auto bytes = sim::save_clock(clock_of(c), ref<uint32_t>(kStartYear));
    const GuestBuffer buffer(bytes.size());
    std::ranges::copy(bytes, ptr<uint8_t>(buffer.at));
    thiscall(kWrite, c.args[0], {buffer.at, uint32_t(bytes.size())});
}
} // namespace

void create_clock(uint32_t self, uint32_t stream) {
    sim::Clock& clock = clock_at(self);
    ref<addr>(self) = kVtable;
    ref<uint32_t>(kStartYear) = sim::kDefaultStartYear;
    if (stream) read(clock, stream);
    else clock.reset(sim::kDefaultStartYear);
    clock.running = clock.stop = clock.stopped = 0;
    clock.step_ms = sim::kStepMs;
    call(kBeginThread, {kThread, 0, self});
}
void set_year(uint32_t clock, uint32_t year) { ref<uint32_t>(kStartYear) = clock_at(clock).year = uint16_t(year); }

void install_clock() {
    replace(0x4dd270, "create clock", {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { create_clock(c.r.ecx, c.args[0]); c.r.eax = c.r.ecx; }, 4);
    replace(kThread, "thread of the clock", {0x8b, 0x4c, 0x24, 0x04, 0xe9}, [](Call& c) { Ports ports; sim::run_clock(ref<sim::Clock>(c.args[0] + kFields), ports); }, 0);
    replace(0x4dd300, "run clock", {0x51, 0x53, 0x8b, 0x1d, 0x94}, run, 0);
    replace(0x4dd4a0, "reset clock", {0x33, 0xc0, 0x89, 0x41, 0x10}, reset, 0);
    replace(0x4dd4d0, "resume clock", {0xc7, 0x41, 0x1c, 0x01, 0x00}, resume, 0);
    replace(0x4dd4e0, "pause clock", {0xc7, 0x41, 0x1c, 0x00, 0x00}, pause, 0);
    replace(0x4dd4f0, "save clock", {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save, 4);
    replace(0x4dd590, "load clock", {0x53, 0x56, 0x8b, 0xf1, 0x57}, load, 4);
    replace(0x4dd650, "set year", {0x8b, 0x44, 0x24, 0x04, 0x66}, [](Call& c) { set_year(c.r.ecx, c.args[0]); }, 4);
    replace(0x4dd670, "destroy clock", {0x53, 0x56, 0x8b, 0xf1, 0x57}, destroy, 0);
}
} // namespace pc2::port
