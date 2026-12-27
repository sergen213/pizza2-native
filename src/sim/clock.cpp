// The clock of the game. It has a thread of its own.
#include "sim/clock.h"
#include <atomic>
#include <cstring>

namespace pc2::sim {
namespace {
constexpr uint32_t kMinute = 60'000;
constexpr int kStepsPerHour = 12, kStepsPerSlot = 3, kSlotsPerHour = 4, kSlotsPerDay = 96, kQuartersPerYear = 4;
bool is_set(int32_t& flag) { return std::atomic_ref(flag).load(std::memory_order_acquire) != 0; }
void set(int32_t& flag, bool on) { std::atomic_ref(flag).store(on, std::memory_order_release); }

void next_slot(Clock& c, ClockPorts& ports) {
    ++c.slot;
    ports.post(ClockEvent::QuarterHour);        // before midnight is applied: at the end of a day it shows slot 96
    if (c.slot >= kSlotsPerDay) {
        c.slot = 0;
        if (++c.quarter == kQuartersPerYear) { ++c.year; c.quarter = 0; }
        ++c.days;
        c.shown_quarter = c.quarter;
    }
    if (c.slot % kSlotsPerHour == 0) {
        c.hour = c.slot / kSlotsPerHour;
        ports.post(ClockEvent::Hour);
        c.pause();
    }
}

// Fields in the order of the file. The order has nothing to do with their meaning.
template <class Clock, class Visit> void visit_saved(Clock& c, Visit visit) {
    visit(c.hour); visit(c.shown_step); visit(c.shown_quarter); visit(c.year); visit(c.days); visit(c.total_hours);
    visit(c.slot); visit(c.quarter); visit(c.step_ms); visit(c.step);
}
} // namespace

void Clock::reset(uint32_t start_year) {
    year = uint16_t(start_year);
    shown_step = hour = shown_quarter = quarter = slot = 0;
    days = 0; total_hours = 0; step = 0;
}
void Clock::resume() { set(running, true); }
void Clock::pause() { set(running, false); }
void Clock::request_stop() { set(stop, true); }
bool Clock::has_stopped() { return is_set(stopped); }

void run_clock(Clock& c, ClockPorts& ports) {
    uint32_t due = ports.game_ms() + uint32_t(c.step_ms), minute = ports.real_ms() + kMinute;
    const auto count_minutes = [&] {
        if (ports.real_ms() <= minute) return;
        minute = ports.real_ms() + kMinute;
        ports.post(ClockEvent::RealMinute);
    };
    c.hour = c.slot / kSlotsPerHour;
    for (;;) {
        while (!is_set(c.running) && !is_set(c.stop)) { ports.nap(); count_minutes(); }
        if (is_set(c.stop)) break;
        int32_t left = int32_t(due - ports.game_ms());
        if (left > c.step_ms || left < 1) {     // after a pause: a whole step from now
            left = c.step_ms;
            due = ports.game_ms() + uint32_t(c.step_ms);
        }
        if (ports.wait_game_ms(uint32_t(left))) break;
        due += uint32_t(c.step_ms);
        count_minutes();
        if (++c.step == kStepsPerHour) c.step = 0;
        c.shown_step = uint8_t(c.step);
        if (c.step % kStepsPerSlot == 0) next_slot(c, ports);
        ports.step_done();
    }
    set(c.stopped, true);
}

std::array<uint8_t, kClockBytes + kStartYearBytes> save_clock(const Clock& c, uint32_t start_year) {
    std::array<uint8_t, kClockBytes + kStartYearBytes> out;
    uint8_t* at = out.data();
    const auto put = [&](const auto& v) { std::memcpy(at, &v, sizeof v); at += sizeof v; };
    visit_saved(c, put);
    put(start_year);
    return out;
}
void load_clock(Clock& c, std::span<const uint8_t, kClockBytes> in) {
    const uint8_t* at = in.data();
    visit_saved(c, [&](auto& v) { std::memcpy(&v, at, sizeof v); at += sizeof v; });
    c.step_ms = kStepMs;
}
void save_clock(const Clock& c, uint32_t start_year, Writer& out) {
    const auto bytes = save_clock(c, start_year);
    out.write(bytes.data(), uint32_t(bytes.size()));
}
void load_clock(Clock& c, int32_t version, uint32_t& start_year, Reader& in) {
    std::array<uint8_t, kClockBytes> bytes;
    in.read(bytes.data(), kClockBytes);
    load_clock(c, bytes);
    if (version >= kFirstVersionWithStartYear) in.read(&start_year, kStartYearBytes);
    else start_year = kDefaultStartYear;
}
} // namespace pc2::sim
