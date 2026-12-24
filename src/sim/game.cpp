#include "sim/game.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot; }
Game& game() { return **g_slot; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
} // namespace pc2::sim
