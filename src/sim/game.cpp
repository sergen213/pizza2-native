#include "sim/game.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

namespace pc2::sim {
namespace { const Ptr<Game>* g_slot = nullptr; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
Game& game() { return **g_slot; }

int32_t Game::own_company() {
    Player* const p = player(user()).get();
    return p ? p->company() : -1;
}
Player& Game::player_of(Company& c) { return *player(c.player()); }
Restaurant* Game::restaurant(int32_t of, int32_t id) {
    Company* const c = company_or_none(of);
    return c ? c->restaurants().at<Restaurant>(id) : nullptr;
}
Warehouse* Game::warehouse(int32_t of, int32_t id) {
    Company* const c = company_or_none(of);
    return c ? c->warehouses().at<Warehouse>(id) : nullptr;
}
Restaurant* Game::restaurant_in(Building& b) { return restaurant(b.company(), b.premises()); }
} // namespace pc2::sim
