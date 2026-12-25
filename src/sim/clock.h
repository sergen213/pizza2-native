#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include "sim/stream.h"

namespace pc2::sim {
// The calendar of a game. A year has four quarters of one played day each, a day 96 quarter hours, a quarter hour three
// steps. A step takes 3125 ms at normal speed.
struct Clock {
    uint16_t year = 0;
    uint8_t shown_step = 0, hour = 0, shown_quarter = 0;
    uint16_t days = 0;                  // since the start of the game
    uint32_t total_hours = 0;           // since the start of the game; the hourly work of the game counts them
    int32_t step = 0;                   // 0..11, within the hour
    int32_t step_ms = 0;
    uint8_t quarter = 0;                // of the year, 0..3
    uint8_t slot = 0;                   // quarter hour of the day, 0..95
    int32_t running = 0, stop = 0, stopped = 0; // shared between threads

    void reset(uint32_t start_year);    // leaves step_ms and the thread flags alone
    void resume();
    void pause();
    void request_stop();
    bool has_stopped();
};
constexpr int32_t kStepMs = 3125;
constexpr uint32_t kDefaultStartYear = 2000;

enum class ClockEvent { RealMinute, QuarterHour, Hour };

// What the clock's thread needs from its surroundings.
class ClockPorts {
public:
    virtual uint32_t game_ms() = 0;             // scaled by the game speed
    virtual uint32_t real_ms() = 0;
    virtual bool wait_game_ms(uint32_t ms) = 0; // true: the program ends
    virtual void nap() = 0;                     // while paused
    virtual void post(ClockEvent) = 0;
    virtual void step_done() = 0;
protected:
    ~ClockPorts() = default;
};
// Body of the clock's thread; returns after request_stop() or when the program ends. The clock pauses itself after every
// hour, until the game has done its hourly work and resumes it.
void run_clock(Clock&, ClockPorts&);

// Saved games, little endian. The start year follows the clock since save version 46.
constexpr size_t kClockBytes = 21, kStartYearBytes = 4;
constexpr int kFirstVersionWithStartYear = 46;
std::array<uint8_t, kClockBytes + kStartYearBytes> save_clock(const Clock&, uint32_t start_year);
void load_clock(Clock&, std::span<const uint8_t, kClockBytes>); // the step length is not taken from the file
void save_clock(const Clock&, uint32_t start_year, Writer&);
void load_clock(Clock&, int32_t version, uint32_t& start_year, Reader&);
} // namespace pc2::sim
