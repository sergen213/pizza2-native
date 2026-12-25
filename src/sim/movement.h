#pragma once
#include <cstdint>

namespace pc2::sim {
struct Game;
struct Person;
// Everybody takes a step. phase: 0..4, five times a second; people outside only move in phase 0.
void move_people(Game&, int32_t phase);
void move_cars(Game&);
} // namespace pc2::sim
