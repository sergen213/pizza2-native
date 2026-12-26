#pragma once
#include "sim/player.h"

namespace pc2::sim {
// A new game as the user has set it up.
struct PlayerChoice {
    int32_t born_talents[Player::kTalents], learned_talents[Player::kTalents], levels[Player::kTalents];
    int32_t field_2c;                                                   // for the player's field with this place
    int32_t campaigns_won;
    int32_t hours;                                                      // of work
};
class PlayerPorts {
public:
    virtual const PlayerChoice& choice() = 0;
protected:
    ~PlayerPorts() = default;
};
void set_player_ports(PlayerPorts&);
} // namespace pc2::sim
