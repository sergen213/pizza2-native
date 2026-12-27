// The end of a game and the list of records.
#include "sim/game_end.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/menu_windows.h"
#include "sim/names.h"
#include "sim/player.h"
#include "sim/random.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_ports.h"

namespace pc2::sim {
void keep_player(Game& g) {
    Player& p = *g.company(g.own_company())->leader();
    KeptPlayer& kept = menu_ports().kept_player();
    std::ranges::copy_n(p.born_talents(), Player::kTalents, kept.player.born_talents);
    std::ranges::copy_n(p.learned_talents(), Player::kTalents, kept.player.learned_talents);
    std::ranges::copy_n(p.levels(), Player::kTalents, kept.player.levels);
    kept.player.missions_ended = p.missions_ended();
    kept.player.campaigns_won = p.campaigns_won();
    kept.player.hours = p.record()->hours();
    const Clock& now = g.clock();
    kept.year = now.year;
    kept.quarter = now.shown_quarter;
    kept.hour = now.hour;
}

namespace {
int32_t points_of(Game& g, Company& c) {
    Ptr<Score> best[kCompanies]{};
    count_best_scores(g, best);
    const int32_t points = best[c.number()]->sums.total;
    for (const Ptr<Score>& s : best) host().release(s.get());
    return points;
}
// Nobody has played in this city: the user is the best, before two names that are invented.
Records first_records(const char* city, const char* user, int32_t points) {
    char file[64];
    std::snprintf(file, sizeof file, "names_%s.txt", city);
    NameTable* const own = menu_ports().load_names(file);
    const NameTable& names = own ? *own : menu_ports().names();
    Records r{};
    std::strcpy(r.places[0].name, user);
    r.places[0].points = points;
    r.places[1].points = points / 5;
    r.places[2].points = points / 10;
    for (int32_t i = 1; i < 3; ++i) names.full_name(int32_t(random().in_range(0, 1)), r.places[i].name, texts()[text_id::kSpace]);
    if (own) window_ports().remove(reinterpret_cast<Object*>(own));
    return r;
}
} // namespace

// The original crashes when the user becomes the second: it takes the points of the one behind him for the address of his name. That also
// happens in every city without records, because it enters the user once more after it has made him the first. Here the others move down
// by one place, as they do when he becomes the first.
void enter_record(Game& g) {
    Company& own = *g.company(g.own_company());
    const int32_t points = points_of(g, own);
    const char* const city = g.played_city().short_name();
    const char* const user = own.leader()->name();
    char key[64];
    std::snprintf(key, sizeof key, "%s.hi", city);
    Records r;
    if (menu_ports().read_record(key, r)) {
        auto* const end = std::end(r.places);
        auto* const place = std::ranges::find_if(r.places, [&](const auto& p) { return points > p.points; });
        if (place != end) {
            for (auto* p = end - 1; p > place; --p) {
                std::strcpy(p->name, p[-1].name);           // what lies behind the name stays, as in the original
                p->points = p[-1].points;
            }
            std::strcpy(place->name, user);
            place->points = points;
        }
    } else r = first_records(city, user, points);
    menu_ports().write_record(key, r);
}
} // namespace pc2::sim
