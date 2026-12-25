#pragma once
#include "sim/player.h"

namespace pc2::sim {
// A new game as the user has set it up.
struct PlayerChoice {
    int32_t born_talents[Player::kTalents], learned_talents[Player::kTalents], levels[Player::kTalents];
    int32_t field_2c, field_30;                                         // for the player's fields with these places
    int32_t portrait;
};
// What players need from parts of the game that are not native yet.
class PlayerPorts {
public:
    virtual const PlayerChoice& choice() = 0;
    virtual void destroy(Object*) = 0;                                  // through its virtual destructor
    virtual Medal* load_medal(Reader&) = 0;
    virtual void save_medal(Medal&, Writer&) = 0;
    virtual Missions* new_missions(Reader*) = 0;                        // nullptr: for a new game
    virtual void save_missions(Missions&, Writer&) = 0;
    virtual Player::Tasks* new_tasks(Reader*) = 0;
    virtual void save_tasks(Player::Tasks&, Writer&) = 0;

    virtual void pass_hour(Missions&, int32_t hour) = 0;
    virtual void pass_hour(Player::Tasks&, int32_t hour) = 0;
    virtual bool has_missions() = 0;                                    // chosen in the start windows
    virtual void choose_mission(Missions&) = 0;
    virtual int32_t announce_mission() = 0;                             // id of the message
    virtual void survived(Missions& of_first_player, Missions&) = 0;    // the mission whose time had to pass
    virtual void remove_message(int32_t id) = 0;
    virtual void close_mission_window() = 0;
    virtual void punish(Missions&) = 0;                                 // and tells it
    virtual void forget_mission(Missions&) = 0;

    virtual double turnover(Company&, int32_t day) = 0;
    virtual void tell_talent(Talent, int32_t level) = 0;
protected:
    ~PlayerPorts() = default;
};
void set_player_ports(PlayerPorts&);
} // namespace pc2::sim
