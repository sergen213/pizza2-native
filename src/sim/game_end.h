#pragma once
// What stays when a game is over.
#include <cstddef>
#include <cstdint>
#include "sim/player_ports.h"

namespace pc2::sim {
struct Game;
// The player for the next attempt at a lost mission, or for the next city of the campaign. Of the date only the year is used.
struct KeptPlayer {
    PlayerChoice player;
    uint16_t year;
    uint8_t quarter, unused;
    int32_t hour;
};
static_assert(offsetof(KeptPlayer, year) == 0x54 && sizeof(KeptPlayer) == 0x5c);

void keep_player(Game&);
void enter_record(Game&);                                   // the points of the user among the best three of the city, if they are enough
} // namespace pc2::sim
