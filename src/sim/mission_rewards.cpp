// What missions bring and what they cost. The effects that are not here but counted wait for the part of the game that they belong to:
// it looks at Missions::rewards() and punishments().
#include <algorithm>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/missions.h"
#include "sim/player.h"
#include "sim/restaurant.h"

namespace pc2::sim {
namespace {
constexpr int32_t kTwoDays = 48;                                // the game counts these down every hour

Company& user() { return *game().company(game().own_company()); }

template <class Change> void for_employees(Profession profession, Change change) {
    for (Restaurant* r : items<Restaurant>(user().restaurants())) {
        const int32_t count = r->count_staff(uint32_t(kAll));
        for (int32_t i = 0; i < count; ++i) {
            Employee& e = *r->staff().at<Shift>(i)->employee;
            if (profession == Profession::Any || e.profession() == profession) change(e);
        }
    }
}
void change_character(Profession profession, int32_t percent) {
    const auto changed = [percent](int32_t v) { return std::min(v * percent / 100, 100); };
    for_employees(profession, [&](Employee& e) {
        e.set_base_skill(changed(e.base_skill()));
        e.set_base_speed(changed(e.base_speed()));
        e.set_motivation(changed(e.motivation()));
        e.set_base_health(changed(e.base_health()));
    });
}
void change_stars(int32_t change) {
    constexpr int32_t kMostStars = 5;
    for (Restaurant* r : items<Restaurant>(user().restaurants())) r->stars() = std::clamp(r->stars() + change, 0, kMostStars);
    mission_ports().refresh(MissionPorts::News::Stars);
}
void remember_supplier(int32_t& effect) {
    if (effect) ++effect;                                       // also a later one keeps the first supplier
    else if (const int32_t supplier = user().usual_supplier(); supplier >= 0) effect = Missions::supplier_code(supplier);
}
} // namespace

Reward Missions::choose_reward(Kind of) {
    static constexpr int32_t kRewards[][4] = {                  // two choices for every kind, by level
        {1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 15, 16}, {17, 18, 19, 20}, {21, 22, 23, 24}, {25, 26, 27, 28},
        {29, 30, 31, 32}, {33, 34, 35, 36}, {37, 38, 39, 40}, {41, 42, 43, 44}, {45, 46, 47, 48}, {49, 50, 50, 52}, {53, 54, 55, 56},
    };
    const uint32_t choice = random().in_range(0, 1);
    const bool has_headquarters = user().level() > 0;
    const int32_t by_level = has_headquarters && of == Kind::Any && level() == 0 ? 1 : level();
    return Reward(kRewards[uint32_t(of) * 2 + choice][by_level]);
}
Punishment Missions::choose_punishment(Kind of) {
    static constexpr int32_t kPunishments[][4] = {
        {1, 2, 3, 4}, {5, 6, 7, 8}, {9, 10, 11, 12}, {13, 14, 16, 15}, {17, 18, 19, 20}, {21, 22, 23, 24}, {25, 26, 27, 28},
        {29, 30, 31, 28}, {29, 34, 35, 36}, {37, 14, 39, 40}, {41, 42, 43, 44}, {45, 46, 47, 48}, {49, 50, 50, 52}, {49, 50, 55, 56},
    };
    const uint32_t choice = random().in_range(0, 1);
    return Punishment(kPunishments[uint32_t(of) * 2 + choice][level()]);
}

void Missions::give_reward() {
    MissionPorts& ports = mission_ports();
    int32_t& effect = rewards()[std::max(int32_t(reward()), 0)];        // not used for Reward::None
    const int32_t company = game().own_player_company();
    City& city = game().played_city();
    switch (reward()) {
    case Reward::None:
    case Reward::FreeHeadquartersExtension2: break;             // never chosen, does nothing
    case Reward::HalfPriceAttacks:
    case Reward::FreeAttacks: effect = kTwoDays; break;
    case Reward::FreeHandFromPolice: effect = 2 * kTwoDays; break;
    case Reward::LargerInfluence: effect += kTwoDays; break;
    case Reward::CelebrityGuest: effect = 4; break;
    case Reward::FreeHealthResorts: effect += 10; break;
    case Reward::FreeCourses:
    case Reward::FreeRats:
    case Reward::FreeThugAttacks:
    case Reward::FreeGangsterAttacks:
    case Reward::FreeStinkBombs:
    case Reward::FreeCockroaches: effect += 5; break;
    case Reward::Money10000: user().earn(Income::MissionReward, 10'000, kAll, true); break;
    case Reward::Money50000: user().earn(Income::MissionReward, 50'000, kAll, true); break;
    // Two arguments are mixed up in the original: this one goes into the books of the first day, and is lost when there are none.
    case Reward::Money100000: user().earn(Income::MissionReward, 99'999, 1, false); break;
    case Reward::BetterWaiters: change_character(Profession::Waiter, 110); break;
    case Reward::BetterCooks: change_character(Profession::Cook, 110); break;
    case Reward::LowerWages: for_employees(Profession::Any, [](Employee& e) { e.set_wage(e.wage() * 8 / 10); }); break;
    case Reward::Motivation: for_employees(Profession::Any, [](Employee& e) { e.set_motivation(std::min(e.motivation() * 12 / 10, 100)); }); break;
    case Reward::BetterRecipes: ++effect; user().menu_changed(); break;
    case Reward::OfficialFavour: city.official_favour()[company] = 100; break;
    case Reward::PoliceFavour: city.police_attention()[company] = 100; break;
    case Reward::MoreResidents: city.develop(company, true); break;
    case Reward::ExtraStar: change_stars(+1); break;
    case Reward::NewMayor:
        for (int i = 0; i < kCompanies; ++i) {
            constexpr int32_t kFavourOfNewMayor = 60;
            city.donate_to_mayor(i, 0);
            city.mayor_favour()[i] = kFavourOfNewMayor;
        }
        break;
    case Reward::FavouriteIngredients: city.adopt_favourites(company); break;
    case Reward::CheapSupplier: remember_supplier(effect); break;
    case Reward::Popularity: ports.change_opinion(company, +20, kAll); break;
    case Reward::NewTrend: city.new_trend(company); break;
    case Reward::MoreGuests: ports.move_guests(10, company, true); break;
    default: ++effect; break;
    }
    ++user().missions_achieved();
    ++game().player_of(user()).missions_ended();
    ports.refresh(MissionPorts::News::Success);
}

void Missions::punish() {
    MissionPorts& ports = mission_ports();
    int32_t& effect = punishments()[std::max(int32_t(punishment()), 0)];
    const int32_t company = game().own_player_company();
    const int32_t day = game().clock().days;
    City& city = game().played_city();
    switch (punishment()) {
    case Punishment::None:
    case Punishment::MayorDisfavour2:                           // these are never chosen and do nothing
    case Punishment::DearRent2:
    case Punishment::DearRestaurant2:
    case Punishment::DearHeadquartersExtension2:
    case Punishment::DearHeadquarters2:
    case Punishment::DearHeadquartersExtension3: break;
    case Punishment::DearAttacks:
    case Punishment::DearEverything: effect = kTwoDays; break;
    case Punishment::SmallInfluence: effect += kTwoDays; break;
    case Punishment::DearCourses:
    case Punishment::DearHealthResorts:
    case Punishment::DearRats:
    case Punishment::DearThugAttacks:
    case Punishment::DearGangsterAttacks:
    case Punishment::DearStinkBombs:
    case Punishment::DearCockroaches: effect += 5; break;
    case Punishment::Money5000: user().pay(Expense::MissionPenalty, 5'000, false, day); break;
    case Punishment::Money25000: user().pay(Expense::MissionPenalty, 25'000, false, day); break;
    case Punishment::Money50000: user().pay(Expense::MissionPenalty, 50'000, false, day); break;
    case Punishment::Money100000: user().pay(Expense::MissionPenalty, 100'000, false, day); break;
    case Punishment::WorseWaiters: change_character(Profession::Waiter, 95); break;
    case Punishment::WorseCooks: change_character(Profession::Cook, 95); break;
    case Punishment::HigherWages: for_employees(Profession::Any, [](Employee& e) { e.set_wage(e.wage() * 11 / 10); }); break;
    case Punishment::LessMotivation: for_employees(Profession::Any, [](Employee& e) { e.set_motivation(e.motivation() * 9 / 10); }); break;
    case Punishment::WorseRecipes: ++effect; user().menu_changed(); break;
    case Punishment::OfficialDisfavour: city.official_favour()[company] = city.official_favour()[company] * 8 / 10; break;
    case Punishment::PoliceDisfavour: city.police_attention()[company] = city.police_attention_now(company) * 8 / 10; break;
    case Punishment::NoPoliceFavour: city.police_attention()[company] = 0; break;
    case Punishment::MayorDisfavour: city.mayor_favour()[company] = std::min(city.mayor_favour()[company], 25); break;
    case Punishment::FewerResidents: city.develop(company, false); break;
    case Punishment::FewerStars: change_stars(-1); break;
    case Punishment::MissedTrend:
    case Punishment::MissedTrend2:
        for (const Role group : {Role::Yuppie, Role::Teen}) ports.change_opinion(company, -40, int32_t(group));
        break;
    case Punishment::DearSupplier: remember_supplier(effect); break;
    case Punishment::Unpopularity: ports.change_opinion(company, -20, kAll); break;
    case Punishment::FewerGuests: ports.move_guests(10, company, false); break;
    default: ++effect; break;
    }
    ++user().missions_failed();
    ++game().player_of(user()).missions_ended();
    ports.refresh(MissionPorts::News::Failure);
}
void Missions::count_down(int32_t effect, bool of_rewards) {
    int32_t& hours = (of_rewards ? rewards() : punishments())[effect];
    if (hours > 0) --hours;
}
} // namespace pc2::sim
