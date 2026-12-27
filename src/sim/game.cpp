// The players, companies and people of a game.
#include "sim/game.h"
#include <algorithm>
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game_ports.h"
#include "sim/ingredient.h"
#include "sim/items.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"
#include "sim/recipe.h"

namespace pc2::sim {
namespace {
const Ptr<Game>* g_slot = nullptr;
GamePorts* g_ports = nullptr;
}
GamePorts& game_ports() { return *g_ports; }
void set_game_ports(GamePorts& p) { g_ports = &p; }
Game& game() { return **g_slot; }
void set_game_slot(const Ptr<Game>* slot) { g_slot = slot; }
int32_t Game::company_of(int32_t number) { Player* const p = player(number).get(); return p ? p->company() : -1; }
bool has_game() { return bool(*g_slot); }

int32_t Game::own_player_company() {
    const Ptr<Player> p = player(user());
    return p ? p->company() : -1;
}
Missions& Game::missions() { return *player(0)->missions(); }

int32_t Game::company_count() { return int32_t(std::count_if(&company(0), &company(0) + kCompanies, [](Ptr<Company> c) { return bool(c); })); }
Player& Game::player_of(Company& c) { return *player(c.player()); }
Restaurant* Game::restaurant(int32_t number, int32_t id) {
    Company* const c = company_or_none(number);
    return c ? c->restaurants().at<Restaurant>(id) : nullptr;
}
Warehouse* Game::warehouse(int32_t of, int32_t id) {
    Company* const c = company_or_none(of);
    return c ? c->warehouses().at<Warehouse>(id) : nullptr;
}
Restaurant* Game::restaurant_in(Building& b) { return restaurant(b.company(), b.premises()); }
int32_t Game::number_of(const Company* c) {
    for (int32_t i = 0; i < kCompanies; ++i) if (company(i).get() == c) return i;
    return -1;
}
int32_t Game::next_company(int32_t after, bool also_users) {
    // Two mistakes of the original: a place without a company counts as one, and with also_users nothing else does. The places of
    // the last companies are not looked at when there is a gap before them.
    for (int32_t i = after + 1; i < company_count(); ++i)
        if (Company* const c = company_or_none(i); !c || (!also_users && c->number() != own_player_company())) return i;
    return -1;
}
int32_t Game::previous_company(int32_t before, bool also_users) {
    for (int32_t i = before - 1; i != -1; --i) {
        if (i < -1) i = kCompanies - 1;
        if (Company* const c = company_or_none(i); c && (also_users || c->number() != own_player_company())) return i;
    }
    return -1;
}
int32_t Game::count_people(int32_t role) {
    int32_t n = 0;
    for (int32_t i = 0, all = people().count; i < all; ++i) n += role == kAll || int32_t(people().at<Person>(i)->role()) == role;
    return n;
}
int32_t Game::count_people_present(int32_t role, bool only_unemployed) {
    int32_t n = 0;
    for (int32_t i = 0, all = people().count; i < all; ++i) {
        Person* const p = people().at<Person>(i);
        n += !p->is_dead() && int32_t(p->role()) == role && (!only_unemployed || p->hired_by() == -1);
    }
    return n;
}
int32_t Game::restaurants_in(int32_t in_city, int32_t of) { return (of == kAll ? company(own_company()).get() : company_or_none(of))->restaurants_in(in_city); }
List* Game::ingredients_of(uint8_t kind) {
    List* const found = new_list();
    for (int32_t i = 0; i < kIngredients; ++i) if (ingredient(i)->kind() == kind) found->add(ingredient(i).get());
    return found;
}
} // namespace pc2::sim
