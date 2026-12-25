#pragma once
#include <cstdint>

namespace pc2::sim {
struct Game;
struct Person;
// Everybody takes a step. phase: 0..4, five times a second; people outside only move in phase 0.
void move_people(Game&, int32_t phase);
void move_cars(Game&);

// What the movement needs from parts that are not native yet.
class MovementPorts {
public:
    virtual bool is_free_game() = 0;
    virtual void tell_tutorial(int32_t step) = 0;                   // reminds the player
protected:
    ~MovementPorts() = default;
};
void set_movement_ports(MovementPorts&);
} // namespace pc2::sim
