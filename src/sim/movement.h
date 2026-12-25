#pragma once
#include <cstdint>

namespace pc2::sim {
struct Game;
struct Person;
// Everybody takes a step. phase: 0..4, five times a second; people outside only move in phase 0.
void move_people(Game&, int32_t phase);
void move_cars(Game&);

// Steps that are not native in this part of the program yet.
class MovementPorts {
public:
    virtual void restart_animation(Person&) = 0;
    virtual void wait_as_guest(Person&, int32_t phase) = 0;
    virtual void step_inside(Person&) = 0;
    virtual void step_with_plan(Person&, int32_t time_zone) = 0;    // a guest on his way through the day
    virtual void step_outside(Person&) = 0;
    virtual bool is_free_game() = 0;
    virtual void tell_tutorial(int32_t step) = 0;                   // reminds the player
protected:
    ~MovementPorts() = default;
};
void set_movement_ports(MovementPorts&);
} // namespace pc2::sim
