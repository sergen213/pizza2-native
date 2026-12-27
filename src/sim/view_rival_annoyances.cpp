// The page about what can be done against a restaurant of a competitor. Its events are in view_rival.cpp.
#include "sim/annoyance_prices.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/game_queries.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
struct Rule {                                               // which rewards and punishments count for a price
    int32_t *free = nullptr, *dear = nullptr, *half = nullptr, *all_dear = nullptr;
};
int32_t applied(Missions& m, const Rule& r, int32_t price) {
    const auto has = [](const int32_t* counter) { return counter && *counter; };
    if (m.free_attacks() || has(r.free)) return 0;
    if (has(r.half)) return price / 2;
    return has(r.all_dear) || has(r.dear) ? half_as_much_again(price) : price;
}
} // namespace

void fill_rival_annoyances(gui::Window& w) {
    enum { kSummonsPrice = 8005, kFirstOfVermin = 8059, kVerminEnd = 8076, kFirstOfWoodworms = 8090, kWoodwormsEnd = 8104, kVerminButton = 8104, kPunks = 8058,
        kCouriers = 8075 };
    constexpr int32_t kLevelForVermin = 3, kLevelForWoodworms = 4; // of the headquarters
    Game& g = game();
    Restaurant& r = *g.shown_restaurant();
    City& town = *g.city(r.city());
    Company& own = own_company(g);
    Missions& m = missions(g);
    Player& user = g.player_of(own);
    const int32_t number = g.own_player_company();

    const int32_t (&consent)[4] = town.official_consent()[number];
    const int32_t summons = official_price(user.talent(Talent::Politician));
    const struct { int32_t price, chance, percent; } kOffices[] = {{kSummonsPrice, 8007, consent[1]}, {8013, 8015, consent[0]}, {8027, 8029, consent[2]},
        {8031, 8033, town.police_share(number)}};
    for (const auto& o : kOffices) {
        show_price(w, o.price, applied(m, {}, summons));
        show_percent(w, o.chance, o.percent);
    }

    const int32_t punks = kPunkPercent - user.talent(Talent::Gangster),
        vermin = 100 + kVerminPercentForTalent * g.player_of(*g.company_or_none(r.company())).talent(Talent::Guard);
    int32_t *const half = &m.half_price_annoyances(), *const dear = &m.dear_everything();
    const struct { int32_t price_text, coming, there; Job job; Role role; int32_t price; Rule rule; } kJobs[] = {
        {8042, 8044, 8050, Job::Harass, Role::Punk, punks * kHarassing / 100, {.half = half}},
        {8046, 8054, 8056, Job::PlantBomb, Role::Punk, punks * kPainting / 100, {.half = half}},
        {8063, 8065, 8069, Job::PlantStinkBomb, Role::Courier, vermin * kSmallVermin / 100, {&m.free_stink_bombs(), &m.dear_stink_bombs(), half, dear}},
        {8067, 8071, 8073, Job::ReleaseRats, Role::Courier, vermin * kSmallVermin / 100, {&m.free_rats(), &m.dear_rats(), half, dear}},
        {8093, 8095, 8099, Job::ReleaseWoodworms, Role::Courier, vermin * kLargeVermin / 100, {.half = half, .all_dear = dear}},
        {8097, 8101, 8103, Job::ReleaseCockroaches, Role::Courier, vermin * kLargeVermin / 100, {&m.free_cockroaches(), &m.dear_cockroaches(), half, dear}}};
    for (const auto& j : kJobs) {
        show_price(w, j.price_text, applied(m, j.rule, j.price));
        show_number(w, j.coming, count_on_the_way(g, j.job, j.role, r.building().get(), number));
        show_number(w, j.there, count_at_work(g, j.job, j.role, r.building().get(), number));
    }
    const auto show_people = [&](int32_t id, int32_t count) {
        w.set_text_colour(id, warning_if(!count));
        show_number(w, id, count);
    };
    show_people(kPunks, count_unemployed(g, Role::Punk));
    show_people(kCouriers, own.headquarters()->count_visitors(Role::Courier));

    const int32_t level = own.level();
    const auto show_from_level = [&](int32_t needed, int32_t from, int32_t end) {
        if (level >= needed) show_range(w, from, end);
        else hide_range(w, from, end);
    };
    show_from_level(kLevelForWoodworms, kFirstOfWoodworms, kWoodwormsEnd);
    show_from_level(kLevelForVermin, kFirstOfVermin, kVerminEnd);
    show_from_level(kLevelForVermin, kVerminButton, kVerminButton + 1);
}
} // namespace pc2::sim
