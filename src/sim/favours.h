#pragma once
#include "sim/game.h"

namespace pc2::sim {
// How often each reward or punishment currently works for the player: from the family, from offices and from events.
struct Favours : Object {
    int32_t& better_recipes() { return field<int32_t>(0xe8); }
    int32_t& worse_recipes() { return field<int32_t>(0x1cc); }
};
inline Favours& favours_of_player() { return *game().player(0)->field<Ptr<Favours>>(0xa8); }
} // namespace pc2::sim
