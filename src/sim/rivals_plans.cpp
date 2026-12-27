// What a computer player decides to do next.
#include <algorithm>
#include <array>
#include <span>
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/rivals.h"

namespace pc2::sim {
namespace {
std::span<const Plan> members(Plan group) {
    using enum Plan;
    static constexpr Plan kAnything[] = {Branches, Syndicate, Surroundings};
    static constexpr Plan kBranches[] = {BuyRestaurant, ImproveRestaurant, GiveUpRestaurant};
    static constexpr Plan kRestaurant[] = {Furnish, CheckRestaurants, InstructManager, InventRecipe, CheckStores, CheckGuards};
    static constexpr Plan kSyndicate[] = {ManageGangsters, Annoy};
    static constexpr Plan kSurroundings[] = {Advertise, ImproveSecurity, BribeMayor, CheckHeadquarters, CheckProtection};
    switch (group) {
    case Anything: return kAnything;
    case Branches: return kBranches;
    case ImproveRestaurant: return kRestaurant;
    case Syndicate: return kSyndicate;
    case Surroundings: return kSurroundings;
    default: return {};
    }
}
constexpr size_t kMostMembers = 6;
} // namespace

void Rivals::choose_plan(int32_t player) {
    Rival& r = rival(player);
    if (r.intentions()[0].plan != Plan::None) return;
    Intention choice{Intention::kNoRestaurant, 0, uint16_t(player), 0, r.state()};
    while (!choose_from_group(choice)) {}
    intend(player, choice.plan, choice.restaurant, -1);
}

// What keeps a company alive while somebody else decides its strategy.
void Rivals::choose_daily_plan(int32_t player) {
    static constexpr Plan kDaily[] = {Plan::Furnish, Plan::CheckRestaurants, Plan::InstructManager, Plan::CheckStores, Plan::CheckGuards,
        Plan::CheckProtection};
    static_assert(std::size(kDaily) <= kMostMembers);
    if (rival(player).intentions()[0].plan != Plan::None || !rival(player).company()->restaurants().count) return;
    Intention choice{random_restaurant(player), 0, uint16_t(player), 0, Plan::ImproveRestaurant};
    choose_among(kDaily, choice);
    intend(player, choice.plan, choice.restaurant, -1);
}

bool Rivals::choose_from_group(Intention& i) {
    const std::span<const Plan> plans = members(i.plan);
    return plans.empty() || choose_among(plans, i);
}
bool Rivals::choose_among(std::span<const Plan> plans, Intention& i) {
    std::array<Intention, kMostMembers> choices{};
    int32_t sum = 0;
    for (size_t n = 0; n < plans.size(); ++n) {
        choices[n].restaurant = i.restaurant;
        choices[n].player = i.player;
        rate(plans[n], choices[n]);
        sum += choices[n].weight;
    }
    if (sum) {
        int32_t dice = int32_t(random().below(uint32_t(sum)));
        for (size_t n = 0; n < plans.size(); ++n) {
            if (dice < choices[n].weight) {
                i.restaurant = choices[n].restaurant;
                i.plan = choices[n].plan;
                return false;
            }
            dice -= choices[n].weight;
        }
    }
    i.plan = Plan::None;
    return true;
}

void Rivals::rate(Plan plan, Intention& intention) {
    const int32_t player = intention.player, count = rival(player).company()->restaurants().count;
    intention.plan = plan;
    intention.weight = 0;
    // The first open restaurant for which something is or is not done yet.
    const auto first_with = [&](int32_t flag, bool done) -> Restaurant* {
        for (int32_t n = 0; n < count; ++n)
            if (Restaurant* const r = restaurant(player, n, true); r && bool(r->warnings() & flag) == done) return r;
        return nullptr;
    };
    switch (plan) {
    case Plan::Branches: intention.weight = 80; break;
    case Plan::BuyRestaurant: intention.weight = 20; break;
    case Plan::ImproveRestaurant:
        if (count <= 0) break;
        intention.restaurant = random_restaurant(player);
        intention.weight = 20 * count;
        break;
    case Plan::GiveUpRestaurant:
        if (count <= 0) break;
        intention.restaurant = random_restaurant(player);
        intention.weight = 5 * count;
        break;
    case Plan::Furnish:
        if (Restaurant* const r = first_with(Restaurant::EquipmentMissing, true)) { intention.restaurant = r->number(); intention.weight = 100; }
        break;
    case Plan::InventRecipe:
        if (Restaurant* const r = first_with(Restaurant::OwnPizzaChecked, false)) { intention.restaurant = r->number(); intention.weight = 200; }
        break;
    case Plan::CheckStores: intention.weight = first_with(Restaurant::StoreChecked, false) ? 200 : 20; break;
    case Plan::CheckRestaurants: intention.weight = 40; break;
    case Plan::InstructManager: case Plan::CheckGuards: case Plan::Syndicate: intention.weight = 20; break;
    case Plan::Annoy: case Plan::ManageGangsters: intention.weight = 50; break;
    case Plan::Surroundings: intention.weight = 10; break;
    case Plan::Advertise: case Plan::ImproveSecurity: case Plan::BribeMayor: case Plan::CheckHeadquarters: case Plan::CheckProtection:
        intention.weight = 30;
        break;
    default: break;                             // ImproveStaff is only intended after an opening
    }
}

// Puts a plan before all others. The last one is lost when there are too many.
void Rivals::intend(int32_t player, Plan plan, int32_t restaurant, int32_t patience) {
    if (patience == -1) patience = Intention::kPatience;
    Intention* const list = rival(player).intentions();
    for (int32_t i = 0; i < Rival::kIntentions; ++i) if (list[i].plan == plan && list[i].restaurant == restaurant) { forget(player, i); break; }
    std::copy_backward(list, list + Rival::kIntentions - 1, list + Rival::kIntentions);
    list[0].plan = plan;
    list[0].restaurant = restaurant;
    list[0].patience = int16_t(patience);
}
void Rivals::forget(int32_t player, int32_t position) {
    if (position < 0 || position >= Rival::kIntentions) return;
    Intention* const list = rival(player).intentions();
    std::copy(list + position + 1, list + Rival::kIntentions, list + position);
    list[Rival::kIntentions - 1].plan = Plan::None;
    list[Rival::kIntentions - 1].restaurant = Intention::kNoRestaurant;
}
void Rivals::forget_plan(int32_t player, Plan plan, int32_t restaurant) {
    const Intention* const list = rival(player).intentions();
    if (plan == Plan::Forget) for (int32_t i = 0; i < Rival::kIntentions; ++i) if (list[i].restaurant == restaurant) return forget(player, i);
    for (int32_t i = 0; i < Rival::kIntentions; ++i) if (list[i].plan == plan && list[i].restaurant == restaurant) return forget(player, i);
}

void Rivals::carry_out(int32_t player) {
    Rival& self = rival(player);
    const int32_t id = self.intentions()[0].restaurant;
    Plan plan = self.intentions()[0].plan;
    Restaurant* place = nullptr;
    if (id >= 0) {
        Company* const c = game().company_or_none(self.company_number());
        place = c ? c->restaurants().at<Restaurant>(id) : nullptr;
        if (!place) plan = Plan::Forget;
    }
    if (plan == Plan::None || plan == Plan::CloseDown) return;

    // Plans without an action of their own end here, too: forgotten, and the computer player sleeps.
    Outcome outcome = Outcome::Failed;
    switch (plan) {
    case Plan::Sleep: outcome = sleep(player); break;
    case Plan::Forget: outcome = Outcome::Done; break;
    case Plan::BuyRestaurant: outcome = buy_restaurant(player); break;
    case Plan::ImproveStaff: if (place) outcome = improve_staff(*place); break;
    case Plan::Furnish: if (place) outcome = furnish(player, *place, {}); break;
    case Plan::InstructManager: if (place) outcome = instruct_manager(player, *place); break;
    case Plan::InventRecipe: if (place) outcome = invent_recipe(player, *place); break;
    case Plan::CheckRestaurants: outcome = check_restaurants(player); break;
    case Plan::CheckStores: outcome = check_stores(player); break;
    case Plan::CheckGuards: outcome = check_guards(player); break;
    case Plan::Annoy: outcome = annoy(player); break;
    case Plan::ManageGangsters: outcome = manage_gangsters(player); break;
    case Plan::Advertise: outcome = advertise(player); break;
    case Plan::ImproveSecurity: outcome = improve_security(player); break;
    case Plan::BribeMayor: bribe_mayor(player); outcome = Outcome::Done; break;
    case Plan::CheckHeadquarters: outcome = check_headquarters(player); break;
    case Plan::CheckProtection: outcome = check_protection(player); break;
    default: break;
    }
    switch (outcome) {
    case Outcome::Failed:
        forget(player, 0);
        intend(player, Plan::Sleep, Intention::kNoRestaurant, -1);
        break;
    case Outcome::Done: case Outcome::NoMoney: forget_plan(player, plan, id); break;
    case Outcome::TryAgain: {
        // The first place, whatever stands there now: a new restaurant has brought its own plans.
        int16_t& patience = self.intentions()[0].patience;
        if (patience-- != 0 && patience < 1) forget_plan(player, plan, id);
        break;
    }
    case Outcome::GoOn: break;
    }
}

Outcome Rivals::sleep(int32_t player) { return int32_t(game().clock().total_hours) < rival(player).sleeps_until() ? Outcome::GoOn : Outcome::Done; }
void Rivals::sleep_for(int32_t player, int32_t hours) {
    rival(player).sleeps_until() = int32_t(game().clock().total_hours) + hours;
    intend(player, Plan::Sleep, Intention::kNoRestaurant, -1);
}

Restaurant* Rivals::restaurant(int32_t player, int32_t position, bool only_open) {
    Restaurant* const r = rival(player).company()->restaurants().at<Restaurant>(position);
    return r && only_open && r->closed() ? nullptr : r;
}
int32_t Rivals::random_restaurant(int32_t player) {
    const List& all = rival(player).company()->restaurants();
    return all.count ? all.at<Restaurant>(int32_t(random().below(uint32_t(all.count))))->number() : Intention::kNoRestaurant;
}
} // namespace pc2::sim
