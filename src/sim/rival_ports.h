#pragma once
#include <cstdint>

namespace pc2::sim {
struct Rivals;

// The thread of the computer players and its time.
class RivalPorts {
public:
    virtual uint32_t game_ms() = 0;                                     // runs with the speed of the game, and so does this
    virtual void wait_game_ms(uint32_t ms) = 0;
    virtual void sleep(uint32_t ms) = 0;                                // real time
    virtual bool program_ends() = 0;
    virtual void start_thread(Rivals&) = 0;                             // which calls Rivals::run()
    virtual void thread_hangs(int32_t position) = 0;                    // for the log
protected:
    ~RivalPorts() = default;
};
void set_rival_ports(RivalPorts&);
RivalPorts& rival_ports();
} // namespace pc2::sim
