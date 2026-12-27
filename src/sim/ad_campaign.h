#pragma once
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
// What a company advertises: itself, one of its restaurants or on a poster. What it does to the people around a house is its Influence.
struct AdCampaign : Object {
    static constexpr uint32_t kBytes = 0x30;
    static constexpr int32_t kNone = -1;
    enum class Kind : int32_t { Company = 1, Restaurant = 2, Poster = 3 };
    enum Praise : int32_t { Prices = 1, Menu = 2, Room = 4, Staff = 8 };    // bits of praises()

    int32_t& running() { return field<int32_t>(0x04); }
    Kind& kind() { return field<Kind>(0x08); }
    int32_t& restaurant() { return field<int32_t>(0x0c); }              // id or kNone
    int32_t& slogan() { return field<int32_t>(0x10); }                  // 1..12, every group of guests likes others; 0: none
    int32_t& praises() { return field<int32_t>(0x14); }
    int32_t& ingredient() { return field<int32_t>(0x18); }              // that guests shall like, plus 1; 0: none
    int32_t& against() { return field<int32_t>(0x1c); }                 // number of a company or kNone. The one with number 0 does not count
    int32_t& daily_cost() { return field<int32_t>(0x20); }              // a day is a quarter
    int32_t& unused_24() { return field<int32_t>(0x24); }               // always 0, and saved
    int32_t& effect() { return field<int32_t>(0x28); }                  // when it began
    int32_t& place() { return field<int32_t>(0x2c); }                   // of the poster, on the map

    void create();
    void load(Reader&);                                                 // into new memory
    void save(Writer&);
    void* destroy_and_release(int32_t release);                         // original code calls it through the vtable
    void set_kind(Kind);                                                // with its usual cost
    void start(int32_t on, int32_t company);                            // 0: stop
    int32_t strength(int32_t cost);                                     // percent; kNone: at the present cost
    int32_t rating(int32_t company);                                    // 0..100, average of all groups of guests
    int32_t rating_for(int32_t company, int32_t group);
    int32_t expected_effect(int32_t company);
};
int32_t bar_length(int32_t rating);                                     // in windows: the better half takes more room
} // namespace pc2::sim
