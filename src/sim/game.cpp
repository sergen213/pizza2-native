#include "sim/game.h"
#include <algorithm>
#include "sim/company.h"
#include "sim/player.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot = nullptr; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
Game& game() { return **g_slot; }
int32_t Game::company_of(int32_t number) { Player* const p = player(number).get(); return p ? p->company() : -1; }
bool has_game() { return bool(*g_slot); }

int32_t Game::own_player_company() {
    const Ptr<Player> p = player(user());
    return p ? p->company() : -1;
}
int32_t Game::company_count() { return int32_t(std::count_if(&company(0), &company(0) + kCompanies, [](Ptr<Company> c) { return bool(c); })); }
Player& Game::player_of(Company& c) { return *player(c.player()); }
Restaurant* Game::restaurant(int32_t number, int32_t id) {
    Company* const c = company_or_none(number);
    return c ? c->restaurants().at<Restaurant>(id) : nullptr;
}
} // namespace pc2::sim
