#include "sim/game.h"
#include "sim/player.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot = nullptr; }
Game& game() { return **g_slot; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }

int32_t Game::own_player_company() {
    const Ptr<Player> p = players()[own_player()];
    return p ? p->company() : -1;
}
Missions& Game::missions() { return *players()[0]->missions(); }
} // namespace pc2::sim
