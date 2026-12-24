#pragma once
#include <cstddef>
#include <cstdint>

namespace pc2::sim {
// What the player chose before the game began. Only the fields that the city proposes or reads.
struct GameSettings {
    uint8_t free_game, unknown_01[3];               // 0: mission or campaign
    int32_t difficulty;
    int32_t population;
    int32_t play_time;
    int32_t start_headquarters;
    uint8_t has_start_headquarters, unknown_15[3];
    int32_t most_headquarters;
    uint8_t has_most_headquarters, rivals_have_restaurants, unknown_1e[10];
    int32_t goals[3];
};
static_assert(offsetof(GameSettings, most_headquarters) == 0x18 && offsetof(GameSettings, goals) == 0x28);
} // namespace pc2::sim
