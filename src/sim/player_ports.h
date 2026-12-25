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
// What players need from parts of the game that are not native yet.
class PlayerPorts {
public:
    virtual const PlayerChoice& choice() = 0;
    virtual void destroy(Object*) = 0;                                  // through its virtual destructor

    virtual bool has_missions() = 0;                                    // chosen in the start windows
    virtual int32_t announce_mission() = 0;                             // id of the message

    virtual double turnover(Company&, int32_t day) = 0;
    virtual void tell_talent(Talent, int32_t level) = 0;
protected:
    ~PlayerPorts() = default;
};
void set_player_ports(PlayerPorts&);
} // namespace pc2::sim
