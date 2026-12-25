#include "sim/game.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot = nullptr; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
Game& game() { return **g_slot; }
bool has_game() { return bool(*g_slot); }
} // namespace pc2::sim
