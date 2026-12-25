#include "sim/game.h"
#include "sim/player.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot = nullptr; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
Game& game() { return **g_slot; }
int32_t Game::company_of(int32_t number) { Player* const p = player(number).get(); return p ? p->company() : -1; }
} // namespace pc2::sim
