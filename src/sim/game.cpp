#include "sim/game.h"
#include <algorithm>

namespace pc2::sim {
namespace { Ptr<Game>* g_slot = nullptr; }
Game& game() { return **g_slot; }
void set_game_slot(Ptr<Game>& slot) { g_slot = &slot; }

int32_t Game::own_player_company() {
    const Ptr<Player> p = players()[own_player()];
    return p ? p->company() : -1;
}
int32_t Game::company_count() { return int32_t(std::count_if(companies(), companies() + kCompanies, [](Ptr<Company> c) { return bool(c); })); }
Restaurant* Game::restaurant(int32_t company_number, int32_t id) {
    Company* const c = company(company_number);
    return c ? c->restaurants().at<Restaurant>(id) : nullptr;
}
} // namespace pc2::sim
