// What a player has to reach in a campaign, and whether he has.
#include "sim/goals.h"
#include <algorithm>
#include <limits>
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/game_queries.h"
#include "sim/game_start.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/map.h"
#include "sim/messages.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/settings.h"
#include "sim/stream.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/warehouse.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHoursOfYear = 4 * 24;            // a day is a quarter

template <class F> int32_t count_restaurants(Company& c, F fits) {
    int32_t n = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) n += fits(*r);
    return n;
}
template <class F> void for_rivals(F f) {
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company(i).get(); c && c->number() != game().own_player_company()) f(*c);
}
bool all_have_own_ingredients(Company& c, int32_t& is_supplied) {
    bool all = true;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        is_supplied = 0;
        for (Warehouse* w : items<Warehouse>(c.warehouses())) if (w->supplies(r->number())) is_supplied = 1;
        all &= is_supplied != 0;
    }
    return all;
}
bool some_rival_is_unpopular(int32_t& guests) {
    int32_t enemies[kCompanies] = {};
    guests = 0;
    const int32_t own = game().own_player_company();
    for (Person* p : items<Person>(game().people())) {
        if (!p->is_guest()) continue;
        ++guests;
        for (int c = 0; c < kCompanies; ++c) if (c != own && p->opinion(c) < 0) ++enemies[c];
    }
    return std::ranges::any_of(enemies, [&](int32_t n) { return n > guests / 10; });
}
// All restaurants have to be rustic. One of them may be noble.
bool is_well_furnished(Company& c, int32_t& noble) {
    noble = 0;
    for (Restaurant* r : items<Restaurant>(c.restaurants())) {
        const auto style = Map::Style(r->style_of_room());
        if (style == Map::Style::Simple || style == Map::Style::Modern || style == Map::Style::Bare) return false;
        noble += style == Map::Style::Noble;
    }
    return noble < 2;
}
bool is_in_profit(Restaurant& r) {
    const int today = game().clock().days;
    const float spent = float(r.expenses(kAll, kAll, today));
    const double earned = r.income(kAll, kAll, today);
    return earned >= spent && earned > 0;
}
} // namespace

void Goals::create() {
    CityFile& city = game().city(game().current_city())->file();
    const GameSettings& chosen = city_work_ports().settings();
    const bool free_game = chosen.free_game;
    vtable() = host().vtable(Class::Goals);
    if (free_game) {
        constexpr int32_t kForEver = 11;
        hours_left() = chosen.play_time == kForEver ? std::numeric_limits<int32_t>::max() : chosen.play_time * kHoursOfYear;
    } else hours_left() = city.play_time * kHoursOfYear;
    for (int i = 0; i < kActive; ++i) {
        kind(i) = free_game ? chosen.goals[i] : city.goals[i];
        achieved(i) = 0;
    }
    std::fill_n(&progress(0), kKinds, 0);
    special() = city.special;
    is_over() = free_game ? -1 : city.special - 1;
    tutorial_step() = free_game ? kTutorialEnd + 1 : city.special == 1 ? 0 : kTutorialEnd + 2;
    is_won() = 0;
}
void Goals::create(Reader& r) {
    vtable() = host().vtable(Class::Goals);
    load(r);
}
void Goals::load(Reader& r) {
    r.read(&kind(0), kActive * 4);
    r.read(&progress(0), kKinds * 4);
    r.get(hours_left());
    r.read(&achieved(0), kActive);
    r.get(special());
    r.get(is_won());
    r.get(is_over());
    r.get(tutorial_step());
}
void Goals::save(Writer& w) {
    w.write(&kind(0), kActive * 4);
    w.write(&progress(0), kKinds * 4);
    w.put(hours_left());
    w.write(&achieved(0), kActive);
    w.put(special());
    w.put(is_won());
    w.put(is_over());
    w.put(tutorial_step());
}

bool Goals::is_wanted(int32_t of_kind) { return std::find(&kind(0), &kind(0) + kActive, of_kind) != &kind(0) + kActive; }
void Goals::set_progress(int32_t of_kind, int32_t value) { if (is_wanted(of_kind)) progress(of_kind) = value; }
void Goals::add_progress(int32_t of_kind) {
    for (int i = 0; i < kActive; ++i) if (kind(i) == of_kind) ++progress(of_kind);
}

// The original counts for all three goals with one variable. Some goals begin with what the one before them left there.
bool Goals::is_reached(int32_t of_kind, Company& own, bool day_is_over, int32_t& count) {
    const auto visits = [&](Role group, int32_t percent) { return day_is_over && share_of_visits(game(), int32_t(group), own.number()) >= percent; };
    const auto sales = [](int32_t percent) { return share_of_sales(game(), game().own_player_company()) >= percent; };
    const int32_t yesterday = game().clock().days - 1;
    switch (of_kind) {
    case kHeadquarters: return own.level() > (city_work_ports().settings().free_game ? 5 : 2);
    case kOwnRestaurant: return own.built_restaurants() != 0;
    case kLargerRestaurant: return (count += count_restaurants(own, [](Restaurant& r) { return r.bought() == 1 && r.size() > 0; })) > 0;
    case kFiveLargest: return (count += count_restaurants(own, [](Restaurant& r) { return r.bought() == 1 && r.size() > 1; })) > 5; // so it takes six
    case kOwnIngredients: return all_have_own_ingredients(own, count);
    case kEvent6: return progress(of_kind) >= 10;
    case kEvent1: case kEvent7: case kEvent18: case kEvent20: case kEvent25: return progress(of_kind) > 0;
    case kEvent19: case kEvent29: return progress(of_kind) > 1;
    case kProtectionMoney: return progress(of_kind) >= 40'000;
    case kStar: return count_restaurants(own, [](Restaurant& r) { return r.stars() > 0; }) > 0;
    case kFourStars: return (count += count_restaurants(own, [](Restaurant& r) { return r.stars() > 3; })) > 0;
    case kUnpopularRival: return some_rival_is_unpopular(count);
    case kBestPizza: {
        if (!day_is_over) return false;
        const int32_t sold = own.most_sold(yesterday);
        for_rivals([&](Company& c) { count = std::max(count, c.most_sold(yesterday)); });
        return sold > 0 && sold >= count * 2;
    }
    case kHalfOfAllPizzas: {
        if (!day_is_over) return false;
        const int32_t sold = own.all_sold(yesterday);
        for_rivals([&](Company& c) { count += c.all_sold(yesterday); });
        return sold > 0 && sold >= count;
    }
    case kPoliceStations: return game().city(game().current_city())->count(BuildingType::Police) > 2;
    case kStayUntilTheEnd: case kStayInBusiness: return !hours_left();
    case kFurnishedRoom: return is_well_furnished(own, count);
    case kFiveInProfit: return own.restaurants().count >= 5 && (count = count_restaurants(own, is_in_profit)) > 4;
    case kBestWorkers: {
        const int32_t best = own.average_worker();
        bool beaten = false;
        for_rivals([&](Company& c) { count = c.average_worker(); beaten |= count > best; });
        return !beaten;
    }
    case kMoney100000: return own.money() >= 100'000;
    case kMoney250000: return own.money() >= 250'000;
    case kMoney500000: return own.money() >= 500'000;
    case kMoney1000000: return own.money() >= 1'000'000;
    case kMoney2000000: return own.money() >= 2'000'000;
    case kSales50: return sales(50);
    case kSales70: return sales(70);
    case kSales80: return sales(80);
    case kVisits50: return visits(Role(kAll), 50);
    case kVisits80: return visits(Role(kAll), 80);
    case kLoutsAndBigShots70: return visits(Role::Lout, 70) && visits(Role::BigShot, 70);
    case kKids60: return visits(Role::Kid, 60);
    case kTeens60: return visits(Role::Teen, 60);
    case kStudents60: return visits(Role::Student, 60);
    case kLouts60: return visits(Role::Lout, 60);
    case kYuppies60: return visits(Role::Yuppie, 60);
    case kBigShots60: return visits(Role::BigShot, 60);
    case kGothics60: return visits(Role::Gothic, 60);
    case kTourists60: return visits(Role::Tourist, 60);
    }
    return false;
}
void Goals::check(int32_t hour, bool give_all) {
    Company& own = *game().company(game().own_company());
    int32_t count = 0;
    int unused = 0;
    for (int i = 0; i < kActive; ++i) {
        if (achieved(i) == 1) continue;
        if (kind(i) == kUnused) ++unused;
        else if (is_reached(kind(i), own, hour == 0, count)) achieved(i) = 1;
    }
    if (give_all) std::fill_n(&achieved(0), kActive, uint8_t(1));
    const auto reached = std::count_if(&achieved(0), &achieved(0) + kActive, [](uint8_t a) { return a != 0; });
    if (reached == kActive - unused && unused != kActive) is_won() = 1;

    // The player also wins when all others have given up. So it is when there never were any.
    int others = 0, given_up = 0;
    for (int p = 0; p < kCompanies; ++p) {
        if (!game().player(p) || game().player(p)->company() == game().own_player_company()) continue;
        ++others;
        if (game().rivals()->rival(p).state() == Plan::CloseDown) ++given_up;
    }
    if (others == given_up) is_won() = 1;
    if (!is_won()) return;
    game().messages().tell(statement::kCampaignWon, MessageKind::Victory, 1, 4, nullptr, false, texts()[text_id::kCampaignWon],
        texts()[text_id::kAllGoalsAchieved]);
    ++game().player_of(own).campaigns_won();
}
void Goals::pass_hour(int32_t hour) {
    if (is_won()) return;
    --hours_left();
    check(hour, false);
    if (!hours_left() && !is_won()) lose_campaign();
}
Goals& users_goals() { return *game().player(0)->tasks(); }
void lose_campaign() {
    constexpr int32_t kMissionLost = 3, kGameLost = 5;          // reasons why the game ends
    program().game_is_left = city_work_ports().settings().free_game ? kGameLost : kMissionLost;
    window_ports().menu().tell_game(gui::Note(GameNote::TimeIsUp), 0);
}
} // namespace pc2::sim
