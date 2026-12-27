// Missions: who offers one, what it asks for, and when it is done.
#include "sim/missions.h"
#include <algorithm>
#include <ranges>
#include <string>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_windows.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/messages.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int kPerLevel = 3;
constexpr int32_t kFullHeadquarters = 6;
constexpr int32_t kGood = 80, kNotBad = 50;                                     // percent of ratings

constexpr int32_t kHours[kMissions] = {                                         // by Mission; three for each level
    48, 48, 48, 6, 12, 8, 12, 48, 12, 24, 12, 24,
    24, 24, 24, 12, 24, 12, 48, 48, 48, 48, 80, 48,
    24, 48, 24, 24, 36, 48, 48, 48, 48, 48, 48, 48,
};

uint32_t between(int32_t low, int32_t high) { return random().in_range(low, uint32_t(high)); }
Company& user() { return *game().company(game().own_company()); }
Player& leader() { return *game().player(game().user()); }
int32_t crimes(Company& c) { return c.annoyances() + c.attacks() + c.fights(); }
int32_t headquarters_level() { return game().played_city().headquarters_level()[game().own_player_company()]; }

// 3, 2 or 1 above the limit for it, else 0
template <class T> int32_t level_above(T value, T most, T much, T some) { return value > most ? 3 : value > much ? 2 : value > some ? 1 : 0; }

template <class Rating> bool any_restaurant(Rating rating) {
    for (Restaurant* r : items<Restaurant>(user().restaurants()))
        for (int group = 0; group < kGuestGroups; ++group) if (rating(*r, group)) return true;
    return false;
}
void tell_result(int32_t statement, int32_t title, int32_t text, const char* effect) {
    const std::string words = std::string(texts()[text]) + " \n " + effect;
    game().messages().tell(statement, MessageKind::General, -1, -1, nullptr, false, texts()[title], words.c_str());
}
void tell_of_reward(Reward r) {
    constexpr int32_t kNoReward = 1286;     // check() tells of a success without one; the original then shows this text, which is about houses
    tell_result(statement::kMissionDone, text_id::kMissionDone, text_id::kMissionDoneText, r == Reward::None ? texts()[kNoReward]
        : phrases::kRewards[int32_t(r) - 1]);
}
} // namespace

// What the user reads about the end of a mission.
void close_mission_letter() {
    constexpr int32_t kMission = 4567;                                          // what the dialog of a mission answers to "no"
    if (game().dialog() && game().dialog_no() == kMission) close_dialog(game());
}
void tell_of_punishment(Punishment p) {
    tell_result(statement::kMissionFailed, text_id::kMissionFailed, text_id::kMissionFailedText, phrases::kPenalties[int32_t(p) - 1]);
}

// ---- The object -------------------------------------------------------------------------------------------------------------
void Missions::create() {
    counted().create(0);
    vtable() = host().vtable(Class::Missions);
    forget();
    std::fill_n(had_giver(), kGivers, 0);
    std::fill_n(rewards(), kEffects, 0);
    std::fill_n(punishments(), kEffects, 0);
    hours_to_offer() = int32_t(between(13, 22));
}
void Missions::create(Reader& r) {
    counted().create(0);
    vtable() = host().vtable(Class::Missions);
    load(r);
}
void Missions::destroy() {
    vtable() = host().vtable(Class::Missions);
    counted().destroy();
}
void Missions::load(Reader& r) {
    r.get(offered());
    r.read(had_giver(), kGivers * sizeof(int32_t));
    r.get(level());
    r.get(kind());
    r.get(mission());
    r.get(hours_left());
    r.get(reward());
    r.get(punishment());
    r.get(giver());
    r.get(hours_to_offer());
    r.get(accepted());
    r.get(letter());
    r.get(amount());
    r.get(noted());
    r.read(rewards(), kEffects * sizeof(int32_t));
    r.read(punishments(), kEffects * sizeof(int32_t));
    const auto count = r.get<int32_t>();
    for (int32_t i = 0; i < count; ++i) counted().add(r.get<uint32_t>());
}
void Missions::save(Writer& w) {
    w.put(offered());
    w.write(had_giver(), kGivers * sizeof(int32_t));
    w.put(level());
    w.put(kind());
    w.put(mission());
    w.put(hours_left());
    w.put(reward());
    w.put(punishment());
    w.put(giver());
    w.put(hours_to_offer());
    w.put(accepted());
    w.put(letter());
    w.put(amount());
    w.put(noted());
    w.write(rewards(), kEffects * sizeof(int32_t));
    w.write(punishments(), kEffects * sizeof(int32_t));
    const int32_t count = counted().count;
    w.put(count);
    for (int32_t i = 0; i < count; ++i) w.put(counted().find(i));
}
void Missions::forget() {
    offered() = false;
    level() = -1;
    kind() = Kind::None;
    mission() = Mission::None;
    hours_left() = -1;
    reward() = Reward::None;
    punishment() = Punishment::None;
    giver() = -1;
    accepted() = false;
    letter() = -1;
    noted() = Mission::None;
    amount() = -1;
    counted().clear();
}

// ---- How the givers judge the user --------------------------------------------------------------------------------------------
int32_t Missions::underworld_talent() { return level_above(leader().talent(Talent::Gangster) + leader().talent(Talent::Guard), 4, 2, 0); }
int32_t Missions::public_talent() { return level_above(leader().talent(Talent::Politician) + leader().talent(Talent::Salesperson), 4, 2, 0); }
int32_t Missions::business_talent() { return level_above(leader().talent(Talent::Purchaser) + leader().talent(Talent::Expert), 4, 2, 0); }
int32_t Missions::underworld_staff() {
    int32_t all = 0;
    for (const Role role : {Role::Courier, Role::Thug, Role::Gangster}) all += user().available(int32_t(role));
    return level_above(all, 20, 10, 4);
}
int32_t Missions::wealth() { return level_above(user().money(), 1'000'000.0, 500'000.0, 100'000.0); }
int32_t Missions::medal_share() {                       // in those of all companies
    int32_t all = 0;
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) all += game().player_of(*c).medals().live;
    if (all <= 0) return 0;
    const int32_t share = 100 / all * game().player_of(user()).medals().live;   // the first division is rounded already
    return share > 60 ? 3 : share > 48 ? 2 : share != 0;
}
int32_t Missions::best_restaurant() {
    int32_t best = 0;
    for (Restaurant* r : items<Restaurant>(user().restaurants()))
        for (int group = 0; group < kGuestGroups; ++group) best = std::max(best, int32_t(r->rating(group, true)));
    return level_above(best, 80, 59, 40);
}
int32_t Missions::best_staff() {
    int32_t best = 0;
    for (Restaurant* r : items<Restaurant>(user().restaurants())) {
        const int32_t count = r->count_staff(uint32_t(kAll));
        int32_t sum = 0;
        for (int32_t i = 0; i < count; ++i) {
            Employee& e = *r->staff().at<Shift>(i)->employee;
            sum += e.motivation() + e.health();
        }
        if (count) best = std::max(best, sum / (2 * count));
    }
    return level_above(best, 80, 59, 40);
}
int32_t Missions::bad_reputation() {
    const int32_t (&r)[3] = user().reputations();
    const int32_t average = (r[0] + r[1] + r[2]) / 3;
    return average > 90 ? 0 : average > 70 ? 1 : average > 50 ? 2 : 3;
}
int32_t Missions::income_share() {
    const auto sales = [](Company& c) { return c.income(kAll, kAll, kAll); };
    float all = 0;
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) all = float(sales(*c) + double(all));
    const double own = sales(user());
    return all > 0 ? level_above(int32_t(100.0 / double(all) * own), 60, 49, 39) : 0;
}
int32_t Missions::crime_share() {
    int32_t all = 0;
    for (int i = 0; i < kCompanies; ++i) if (Company* const c = game().company_or_none(i)) all += crimes(*c);
    if (all <= 0) return 0;
    return level_above(100 / all * (crimes(user())), 80, 59, 39);
}
int32_t Missions::medals_won() {
    int32_t all = 0;
    for (const uint8_t n : user().medal_counts()) all += n;     // the program never sets these
    return level_above(all, 5, 3, 0);
}
int32_t Missions::headquarters() {
    static constexpr int32_t kByLevel[kFullHeadquarters + 1] = {0, 0, 1, 2, 2, 3, 3};
    return kByLevel[headquarters_level()];
}
int32_t Missions::level_for(int32_t giver) {
    switch (giver) {
    case 0: return underworld_talent();
    case 1: return underworld_staff();
    case 2: return wealth();
    case 3: return medal_share();
    case 4: return best_restaurant();
    case 5: return best_staff();
    case 6: return bad_reputation();
    case 7: return public_talent();
    case 8: return business_talent();
    case 9: return income_share();
    case 10: return crime_share();
    case 11: return medals_won();
    case 12: return headquarters();
    default: return giver;
    }
}

// ---- What a mission asks for --------------------------------------------------------------------------------------------------
Mission Missions::take(Mission first_of_kind, int32_t choice) {
    const int32_t n = int32_t(first_of_kind) + level() * kPerLevel + choice;
    hours_left() = kHours[n];
    return Mission(n);
}
Mission Missions::choose_from_underworld() {
    int32_t first = 0, last = 2;
    if (headquarters_level() == kFullHeadquarters && level() == 0) level() = 1;     // nothing to extend
    if (level() == 0) {
        constexpr int32_t kMostPoliceStations = 5;
        if (game().played_city().police_stations() >= kMostPoliceStations) first = 1;
        if (user().headquarters()) last = 1;
    }
    // The original looks for a competitor with a warehouse to attack here, but does not use the answer: nobody ever asks for that.
    if (level() == 2) first = 1;
    between(first, last);                               // the first choice is thrown away
    return take(Mission::BuildPoliceStation, int32_t(between(first, last)));
}
Mission Missions::choose_about_business() {
    constexpr int32_t kMostRestaurants = 20, kLargest = 2;
    Company& c = user();
    const auto largest = [&] {
        return int32_t(std::ranges::count_if(std::views::iota(0, c.restaurants().count), [&](int32_t i) {
            return c.restaurants().at<Restaurant>(i)->size() == kLargest;
        }));
    };
    int32_t first = 0, last = 2;
    if (level() == 0 && c.restaurants().count == 0) first = c.warehouses().count ? 1 : 2;
    if (level() == 1 && c.restaurants().count == kMostRestaurants) last = largest() == kMostRestaurants ? 0 : 1;
    if (level() == 2) {
        bool guards = false;
        for (int i = 0; i < kCompanies && !guards; ++i) if (Company* const other = game().company_or_none(i))
            for (Restaurant* r : items<Restaurant>(other->restaurants())) if (r->building()->count_visitors(Role::Guard)) { guards = true; break; }
        if (!guards) last = 1;
    }
    int32_t choice = int32_t(between(first, last));
    if (choice == 1) {                                  // only if there is something to extend
        if (level() == 1 && largest() == c.restaurants().count) choice = c.restaurants().count == kMostRestaurants ? 0 : 2;
        else if (level() == 0 && c.warehouses().count == 0) choice = between(0, 1) ? 0 : 2;
    }
    constexpr int32_t kMoney = 200'000, kMuchMoney = 300'000, kManyRestaurants = 20;
    if (choice == 2 && level() == 2) amount() = kMoney;
    if (choice == 2 && level() == 3) amount() = kMuchMoney;
    if (choice == 0 && level() == 3) amount() = kManyRestaurants;
    return take(Mission::ExtendRestaurant, choice);
}
Mission Missions::choose_about_quality() {
    int32_t first = 0, last = 2;
    switch (level()) {                                  // leave out what the user has reached already
    case 0: if (has_recipe_above(kGood)) first = 1; break;
    case 1: {
        const bool room = has_room_above(kGood);
        if (room) first = 1;
        if (has_menu_above(kGood)) {
            if (room) first = 2;
            else first = last = 0;
        }
        break;
    }
    case 2: if (has_staff_above(kGood)) first = 1; break;
    case 3: if (no_rating_below(kGood)) first = 1; break;
    }
    const auto choice = int32_t(between(first, last));
    constexpr int32_t kFew = 5, kMany = 20;
    if (choice == 2 && level() == 1) amount() = kMany;
    if (choice == 1 && level() == 3) amount() = kMany;
    if (choice == 1 && level() == 0) amount() = kFew;
    return take(Mission::GoodRecipe, choice);
}
Mission Missions::choose_mission() {
    const auto half = [] { return between(0, 100) < 50; };
    switch (kind()) {
    case Kind::Underworld: return choose_from_underworld();
    case Kind::Business: return choose_about_business();
    case Kind::Quality: return choose_about_quality();
    case Kind::UnderworldOrBusiness: return half() ? choose_from_underworld() : choose_about_business();
    case Kind::BusinessOrQuality: return half() ? choose_about_business() : choose_about_quality();
    case Kind::QualityOrUnderworld: return half() ? choose_about_quality() : choose_from_underworld();
    case Kind::Any: {
        constexpr uint32_t kThird = 100;
        const uint32_t n = between(0, 3 * kThird);
        return n < kThird ? choose_from_underworld() : n <= 2 * kThird ? choose_about_business() : choose_about_quality();
    }
    case Kind::None: break;
    }
    return Mission(0);
}

void Missions::offer(int32_t giver, int32_t level, Mission mission, int32_t hours, int32_t amount, Reward reward, Punishment punishment) {
    static constexpr Kind kKinds[kGivers] = {
        Kind::Underworld, Kind::Underworld, Kind::Business, Kind::Business, Kind::Quality, Kind::Quality, Kind::UnderworldOrBusiness,
        Kind::UnderworldOrBusiness,
        Kind::BusinessOrQuality, Kind::BusinessOrQuality, Kind::QualityOrUnderworld, Kind::QualityOrUnderworld, Kind::Any,
    };
    this->amount() = 0;
    if (std::count(had_giver(), had_giver() + kGivers, 1) == kGivers) std::fill_n(had_giver(), kGivers, 0);
    if (giver == kChoose) {
        giver = int32_t(between(0, kGivers - 1));
        do giver = (giver + 1) % kGivers; while (had_giver()[giver]);
    }
    noted() = Mission::None;
    this->giver() = giver;
    had_giver()[giver] = 1;
    this->level() = level == kChoose ? level_for(giver) : level;
    kind() = kKinds[giver];
    this->mission() = choose_mission();
    if (mission != Mission::None) this->mission() = mission;
    // The hours that the caller asks for only decide that it is the usual time for the mission, shortened below.
    if (hours != kChoose && mission != Mission::None) hours_left() = kHours[int32_t(mission)];
    if (amount != kChoose) this->amount() = amount;
    if (hours != kChoose) hours_left() = hours_left() * 6 / 10;
    else if (kind() <= Kind::Quality) hours_left() = hours_left() * 11 / 10;
    else if (kind() != Kind::Any) hours_left() = hours_left() * 9 / 10;
    this->reward() = choose_reward(kind());
    this->punishment() = choose_punishment(kind());
    if (reward != Reward::None) this->reward() = reward;
    if (punishment != Punishment::None) this->punishment() = punishment;
}

// ---- Progress -----------------------------------------------------------------------------------------------------------------
bool Missions::has_recipe_above(int32_t percent) {
    for (Recipe* r : items<Recipe>(user().recipes()))
        for (int group = 0; group < kGuestGroups; ++group) if (r->rating_of(group) > percent) return true;
    return false;
}
bool Missions::has_room_above(int32_t percent) { return any_restaurant([=](Restaurant& r, int group) { return r.room_rating(group) > percent; }); }
bool Missions::has_menu_above(int32_t percent) { return any_restaurant([=](Restaurant& r, int group) { return r.menu_rating(group) > percent; }); }
bool Missions::has_staff_above(int32_t percent) { return any_restaurant([=](Restaurant& r, int group) { return r.staff_rating(group) > percent; }); }
bool Missions::no_rating_below(int32_t percent) { return !any_restaurant([=](Restaurant& r, int group) { return r.rating(group, true) < percent; }); }

bool Missions::everybody_came() {
    if (mission() != Mission::EveryGuest) return true;
    for (Person* p : items<Person>(game().people()))
        if (p->role() <= Role::LastGuest && !p->visits(game().own_player_company())) return false;
    return true;
}
void Missions::note(Mission m, int32_t item) {
    if (!accepted() || m != mission()) return;
    noted() = m;
    if (item != -1) counted().add(uint32_t(item));
}
int32_t Missions::hours_until_next() { return int32_t(between(19, 29)); }
void Missions::succeed() {
    give_reward();
    game().messages().remove(letter(), true);
    hours_to_offer() = hours_until_next();
    tell_of_reward(reward());
    forget();
    close_mission_letter();
}
void Missions::fail() {
    game().messages().remove(letter(), true);
    hours_to_offer() = hours_until_next();
    offered() = false;
    close_mission_letter();
    punish();
    tell_of_punishment(punishment());
    forget();
}
void Missions::check(Mission m, int32_t value, int32_t at_once) {
    if (m > Mission::None && m != mission()) return;
    if (!accepted()) return;
    if (at_once != -1) return succeed();
    if (noted() != mission()) return;
    if (mission() == Mission::EarnMoney || mission() == Mission::EarnMoreMoney) {
        if ((amount() -= value) <= 0) succeed();
        return;
    }
    const int32_t count = counted().count;
    if (value != -1 && counted().position_of(uint32_t(value)) < 0) return;
    if (!everybody_came()) return;
    if (amount() > 0) {
        if (mission() != Mission::LoseNoGuests) {
            if (count < amount()) return;
        } else if (count > amount()) fail();            // and yet the original goes on: the user is told of a success, too, which brings nothing
    }
    succeed();
}
void Missions::count_income(int32_t amount) {
    constexpr Mission kBoth[] = {Mission::EarnMoney, Mission::EarnMoreMoney};
    for (const Mission m : kBoth) note(m);
    for (const Mission m : kBoth) check(m, amount);
}
void Missions::check_limit(Mission m, int32_t most) {
    if (accepted() && m == mission() && counted().count > most) fail();
}
void Missions::work_hour(int32_t hour) {
    const auto reached = [&](Mission m, auto condition) {
        note(m);
        if (condition()) check(m);
    };
    switch (mission()) {
    case Mission::ManyGuestsAtOnce: if (hour % 3 == 0) counted().clear(); break;    // they have to come within three hours
    case Mission::GoodRecipe: reached(mission(), [] { return has_recipe_above(kGood); }); break;
    case Mission::GoodRoom: reached(mission(), [] { return has_room_above(kGood); }); break;
    case Mission::GoodMenu: reached(mission(), [] { return has_menu_above(kGood); }); break;
    case Mission::GoodStaff: reached(mission(), [] { return has_staff_above(kGood); }); break;
    case Mission::NothingBad:
        reached(mission(), [] {
            return has_recipe_above(kNotBad) && has_room_above(kNotBad) && has_menu_above(kNotBad) && has_staff_above(kNotBad) && no_rating_below(kNotBad);
        });
        break;
    case Mission::GoodRestaurant: reached(mission(), [] { return no_rating_below(kNotBad); }); break;
    default: break;
    }
    // Effects that last for some hours
    for (const Reward r : {Reward::FreeAttacks, Reward::LargerInfluence, Reward::HalfPriceAttacks, Reward::FreeHandFromPolice}) count_down(int32_t(r), true);
    for (const Punishment p : {Punishment::DearEverything, Punishment::SmallInfluence, Punishment::DearAttacks}) count_down(int32_t(p), false);
}
} // namespace pc2::sim
