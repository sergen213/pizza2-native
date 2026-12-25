#pragma once
#include "sim/lock.h"
#include "sim/object.h"

namespace pc2::sim {
// Functions that a thread of its own calls again and again.
struct Timer {
    uint32_t function, argument;                    // returns 0: not again
    int32_t period, left;                           // ms
    int32_t id;
    Ptr<Timer> next;
};
static_assert(sizeof(Timer) == 0x18);

struct Timers {
    uint32_t vtable;
    int32_t stop, stopped;                          // shared with the thread
    Ptr<Timer> first;                               // the newest
    Lock lock;
    int32_t next_id;
    uint32_t event;                                 // wakes the thread

    void create();
    void destroy();
    int32_t add(uint32_t function, int32_t period, uint32_t argument); // returns the id; -1: no period
    bool fire(int32_t id);                          // now
    Timer* find(int32_t id);
    bool remove(int32_t id);
    bool remove(Timer*);
    void run();                                     // the thread
};
static_assert(sizeof(Timers) == 0x70);

class TimerPorts {
public:
    virtual void create_lock(Lock&) = 0;
    virtual void destroy_lock(Lock&) = 0;
    virtual uint32_t create_event() = 0;
    virtual void set_event(uint32_t event) = 0;
    virtual void close_event(uint32_t event) = 0;
    virtual void start_thread(Timers&) = 0;
    virtual uint32_t game_ms() = 0;                 // scaled by the game speed
    virtual void wait_game_ms(uint32_t event, uint32_t ms) = 0;
    virtual uint32_t real_ms() = 0;
    virtual void nap() = 0;
    virtual bool call(uint32_t function, uint32_t argument) = 0;
protected:
    ~TimerPorts() = default;
};
void set_timer_ports(TimerPorts&);
} // namespace pc2::sim
