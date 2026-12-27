// Crashes of the original program that a player can trigger. Behaviour is otherwise unchanged.
#include "game/game.h"
#include "game/internal.h"

namespace pc2::game {
namespace {
using namespace guest;
addr g_can_place;
// 0x489180 tests whether the furniture on the pointer fits. With F5 (or another full-screen page) opened while a piece is
// on the pointer there is no map, and the original reads through the null pointer at 0x4ed5ac.
void can_place(Call& c) {
    if (sim::Game& game = ref<sim::Game>(c.r.ecx); !game.shown_map()) { game.can_be_placed() = 0; c.r.eax = 0; return; }
    c.r.eax = thiscall(g_can_place, c.r.ecx, {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4], c.args[5]});
}
} // namespace
void install_fixes() { g_can_place = hook(function::kCanPlace, "can place", can_place, 24); }
} // namespace pc2::game
