#pragma once
#include "sim/object.h"

namespace pc2::sim {
class Reader;
class Writer;
// What a computer player can have in mind.
enum class Plan : int32_t {
    CloseDown = 24,                             // the state of a player who has lost
};
// The mind of one player. The user has one, too.
struct Rival : Object {
    static constexpr size_t kBytes = 0x168;
    int32_t& is_computer() { return field<int32_t>(0xd8); }
    int32_t& exists() { return field<int32_t>(0xdc); }
    Plan& state() { return field<Plan>(0xf0); }
};
// All computer players. They think on a thread of their own, one after the other.
struct Rivals : Object {
    static constexpr int kPlayers = 6;
    int32_t& has_stopped() { return field<int32_t>(0x04); }     // the thread
    int32_t& pause_wanted() { return field<int32_t>(0x08); }
    int32_t& is_paused() { return field<int32_t>(0x0c); }
    uint32_t& thread() { return field<uint32_t>(0x10); }
    int32_t& position() { return field<int32_t>(0x14); }        // in the thread's work, for error messages
    int32_t& stop_wanted() { return field<int32_t>(0x18); }
    Ptr<Object>& drawing() { return field<Ptr<Object>>(0x1c); } // the thread's own access to the display
    void* section() { return &field<uint32_t>(0x20); }
    int32_t& is_thinking() { return field<int32_t>(0x38); }
    Rival& rival(int32_t player) { return field<Rival>(0x3c + size_t(player) * Rival::kBytes); }

    // --- Beginning and end: rivals_life.cpp
    void create();                                              // starts the thread
    void destroy();                                             // waits until the thread has ended, but not for ever
    void load(Reader&);
    void save(Writer&);
};

class RivalsLifePorts {
public:
    virtual Object* open_drawing() = 0;
    virtual void close_drawing(Object&) = 0;
    virtual void create_section(void*) = 0;
    virtual void destroy_section(void*) = 0;
    virtual void start_thread(Rivals&) = 0;
    virtual void sleep(uint32_t ms) = 0;
    virtual void thread_hangs(int32_t position) = 0;            // for the log
protected:
    ~RivalsLifePorts() = default;
};
void set_rivals_life_ports(RivalsLifePorts&);
} // namespace pc2::sim
