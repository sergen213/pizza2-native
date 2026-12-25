#pragma once
// Compares calls at the original's addresses with everything native that belongs to a running game: maps, restaurants, recipes,
// buildings, cities, goals, companies. Other parts can join install_parts().
#include "installed.h"
#include "port/port.h"

namespace pc2::live {
// A copy of the game consists of the calling thread only. If another thread is in the middle of a step at that moment, the copy
// waits for its locks and flags for ever. The threads that draw and that play for the computer mark a step in three flags of the
// game, which they only set under its lock: while this holds the lock and all are 0, no step runs and none begins. One exception: a
// computer player who lets the others go on in the middle of his turn (Rivals::step_aside) takes his flag again without the lock, so
// nobody may be in his turn either.
struct NoStep {
    static constexpr uint32_t kIsThinking = 0x38;   // Rivals::is_thinking()
    sim::Lock& lock = *guest::ref<sim::Ptr<sim::Lock>>(Game::object() + 0x23c);
    NoStep() {
        for (;; Game::pause(1)) {
            lock.enter();
            const guest::addr game = Game::object(), rivals = guest::ref<guest::addr>(game + 0x90);
            const auto is_set = [](guest::addr flag) { return guest::ref<int32_t>(flag) != 0; };
            if (!is_set(game + 0x24c) && !is_set(game + 0x250) && !is_set(game + 0x254) && !(rivals && is_set(rivals + kIsThinking))) break;
            lock.leave();
        }
    }
    ~NoStep() { lock.leave(); }
    NoStep(const NoStep&) = delete;
};

// All native functions of the city and of what it calls. The time stands still for them too.
inline StillPorts& still_ports() { static StillPorts ports; return ports; }
inline void install_parts() {
    port::install_map();
    port::install_restaurant();
    port::install_recipes();
    port::install_city();
    port::install_goals();
    port::install_company();
    sim::set_map_ports(still_ports());
}

// Both copies run the calls; the results and the whole memory have to be equal. The same calls must also do something:
// an empty function in place of the native ones has to be noticed.
// Returns what the calls returned in the original.
inline uint32_t same(const char* what, const std::function<uint32_t()>& calls) {
    static const Installed native(install_parts);
    // First what the original's comparison functions use while it sorts. Then how often the locks of the lists and of the heap were
    // taken: to rate a menu the original makes and deletes some lists twice. Last the eight places of a day plan while it is made.
    CompareOptions options{.ignore = {{0x57df98, 20}, {0x57dfb8, 4}, {0x57dfc0, 28}, {0x579b04, 8}, {0x585798, 8}, {0x580ac8, 8}}, .timeout_ms = 30'000};
    // Buffers of native map functions; the original has these on its stack. The readers of files use those of the game itself.
    for (const port::MapPorts* p : {static_cast<const port::MapPorts*>(&still_ports()), static_cast<const port::MapPorts*>(&port::map_ports())}) {
        options.ignore.emplace_back(p->scratch(), p->kScratchBytes);
        options.ignore.emplace_back(p->stream_buffer(), 1u << 16);
    }
    const NoStep now;                               // before the other locks: a step may need them to come to its end
    const Comparison c = native.compare(calls, options);
    EXPECT_TRUE(c) << what << ": " << c;
    const Comparison nothing = native.compare_with_nothing(calls, options);
    EXPECT_EQ(nothing.outcome, Comparison::Outcome::Different) << what << " has no effect: " << nothing;
    return c.original_result;
}
template <class F> void for_seeds(uint32_t count, F f) { for (uint32_t s = 1; s <= count; ++s) { seed(s * 7919); f(); } }
inline void add(Hash& h, uint32_t v) { h.add(v); }
inline void add_all(Hash& h, const void* p, size_t bytes) { h.add_bytes(p, bytes); }
} // namespace pc2::live
