// The clock and its thread.
#include "port/system.h"
#include "sim/clock.h"
#include <chrono>
#include <thread>
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/game.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/window_ports.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
// The original's object: a vtable, then the clock. Original code still reads the fields, so they stay at their places.
constexpr uint32_t kFields = 4;
static_assert(offsetof(sim::Clock, year) == 0x04 - kFields && offsetof(sim::Clock, shown_step) == 0x06 - kFields
    && offsetof(sim::Clock, hour) == 0x07 - kFields &&
              offsetof(sim::Clock, shown_quarter) == 0x08 - kFields && offsetof(sim::Clock, days) == 0x0a - kFields
              && offsetof(sim::Clock, total_hours) == 0x0c - kFields &&
              offsetof(sim::Clock, step) == 0x10 - kFields && offsetof(sim::Clock, step_ms) == 0x14 - kFields
              && offsetof(sim::Clock, quarter) == 0x18 - kFields &&
              offsetof(sim::Clock, slot) == 0x19 - kFields && offsetof(sim::Clock, running) == 0x1c - kFields && offsetof(sim::Clock, stop) == 0x20 - kFields &&
              offsetof(sim::Clock, stopped) == 0x24 - kFields && sizeof(sim::Clock) == 0x28 - kFields);
constexpr addr kVtable = 0x55c564, kStartYear = 0x57dfbc, kSaveVersion = 0x57c668, kQuitEvent = 0x57c0d8;
constexpr addr kThread = 0x4dd2d0, kBeginThread = 0x54f167; // the library starts it by its address

sim::Clock& clock_at(addr a) { return ref<sim::Clock>(a + kFields); }
sim::Clock& clock_of(const Call& c) { return clock_at(c.r.ecx); }
void nap() { system_call(0x55c08c, {10}); }                       // Sleep()

struct Ports final : sim::ClockPorts {
    uint32_t game_ms() override { return uint32_t(game::game_time_ns() / 1'000'000); }
    uint32_t real_ms() override { return win32::now_ms(); }
    bool wait_game_ms(uint32_t ms) override { return game::wait_game_time(ref<uint32_t>(kQuitEvent), ms); }
    void nap() override { port::nap(); }
    void post(sim::ClockEvent e) override {
        const auto note = e == sim::ClockEvent::RealMinute ? sim::GameNote::MinutePassed : e == sim::ClockEvent::Hour ? sim::GameNote::HourPassed
            : sim::GameNote::QuarterPassed;
        sim::window_ports().menu().tell_game(sim::gui::Note(note), 0);
    }
    void step_done() override { if (sim::has_game()) sim::show_time(sim::game(), nullptr); }
};

void read(sim::Clock& clock, addr stream) {
    FileReader in(stream);
    sim::load_clock(clock, ref<int32_t>(kSaveVersion), ref<uint32_t>(kStartYear), in);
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
    FileWriter out(c.args[0]);
    sim::save_clock(clock_of(c), ref<uint32_t>(kStartYear), out);
}
constexpr Replacement kFunctions[] = {
    {0x4dd270, "create clock",        {0x8b, 0x44, 0x24, 0x04, 0x56}, [](Call& c) { create_clock(c.r.ecx, c.args[0]); c.r.eax = c.r.ecx; }, 4, true},
    {kThread, "thread of the clock", {0x8b, 0x4c, 0x24, 0x04, 0xe9}, [](Call& c) {
        Ports ports;
        sim::run_clock(ref<sim::Clock>(c.args[0] + kFields), ports);
    }, 0, true},
    {0x4dd300, "run clock",           {0x51, 0x53, 0x8b, 0x1d, 0x94}, run, 0, true},
    {0x4dd4a0, "reset clock",         {0x33, 0xc0, 0x89, 0x41, 0x10}, reset, 0, true},
    {0x4dd4d0, "resume clock",        {0xc7, 0x41, 0x1c, 0x01, 0x00}, resume, 0, true},
    {0x4dd4e0, "pause clock",         {0xc7, 0x41, 0x1c, 0x00, 0x00}, pause, 0, true},
    {0x4dd4f0, "save clock",          {0x56, 0x8b, 0xf1, 0x57, 0x8b}, save, 4, true},
    {0x4dd590, "load clock",          {0x53, 0x56, 0x8b, 0xf1, 0x57}, load, 4, true},
    {0x4dd650, "set year",            {0x8b, 0x44, 0x24, 0x04, 0x66}, [](Call& c) { set_year(c.r.ecx, c.args[0]); }, 4, true},
    {0x4dd670, "destroy clock",       {0x53, 0x56, 0x8b, 0xf1, 0x57}, destroy, 0, true},
};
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
    install(kFunctions);
}
} // namespace pc2::port
