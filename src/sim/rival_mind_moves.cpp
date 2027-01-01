// Moves of somebody who decides for a computer player. The functions of the computer players carry them out. The answers are for him:
// he should know what to do better.
#include <algorithm>
#include <format>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/fights.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rival_mind_state.h"
#include "sim/rounding.h"
#include "sim/settings.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNobody = -1;
int32_t now() { return int32_t(game().clock().total_hours); }
std::string too_little(int32_t needed, Company& c) { return std::format("not enough money: {} needed, {} there", needed, truncate(c.money())); }
bool has(Company& c, int32_t money) { return c.money() >= money; }

struct Answer { MoveResult::Kind kind; std::string reason; };
Answer done(std::string s) { return {MoveResult::Kind::Done, std::move(s)}; }
Answer failed(std::string s) { return {MoveResult::Kind::Failed, std::move(s)}; }
Answer impossible(std::string s) { return {MoveResult::Kind::Impossible, std::move(s)}; }

// The level of the headquarters that a computer player needs.
int32_t level_for(Move::Sabotage s) {
    switch (s) {
    using enum Move::Sabotage;
    case Inspection: return int32_t(Annoyance::Official);
    case Punk: case Graffiti: return int32_t(Annoyance::Punks);
    case Cockroaches: case Woodworms: return int32_t(Annoyance::Vermin);
    case Rats: case StinkBomb: case Extortion: return int32_t(Annoyance::Gang);
    case Kidnapping: return int32_t(Annoyance::Kidnapping);
    case DestroyRestaurant: case DestroyHeadquarters: return int32_t(Annoyance::Destruction);
    }
    return 0;
}
std::string needs_level(int32_t level, Company& c) { return std::format("needs headquarters of level {}, there is level {}", level, c.level()); }

struct Mover {
    Rivals& rivals;
    int32_t player;
    Rival& rival = rivals.rival(player);
    Company& own = *rival.company();
    City& city = game().played_city();

    // Null: the answer says why.
    Restaurant* own_restaurant(int32_t number, Answer& a) {
        Restaurant* const r = restaurant_with_mind_number(number);
        if (r && r->company() == own.number()) return r;
        a = impossible(std::format("restaurant {} is not one of yours", number));
        return nullptr;
    }
    static std::string busy(Restaurant& r) {
        if (const int32_t hours = r.building()->hours_of_work(); hours > 0) return std::format("it is being built, wait {} hours", hours);
        if (r.pending_change() >= Restaurant::Hold) return "it is being closed for good";
        if (r.pending_change() != Restaurant::NoChange || r.closed()) return "it is being rebuilt, wait some hours";
        return {};
    }
    static bool is_style(int32_t style) { return style >= -1 && style < kStyles; }
    static bool is_grade(int32_t grade) { return grade >= -1 && grade <= Move::kMostGrade; }
    void want_room(Restaurant& r, const Move& m) {
        if (m.style == -1 && m.grade == -1) return;
        const std::lock_guard l(mind_lock());
        mind_memory(player).rooms[mind_number(r)] = {.style = m.style, .grade = m.grade, .oven_grade = m.grade};
    }

    Answer open(const Move& m) {
        if (!is_style(m.style) || !is_grade(m.grade)) return impossible("there is no such style or grade");
        Building* const b = m.site >= 0 && m.site < city.buildings().count ? city.building(m.site) : nullptr;
        if (!b) return impossible(std::format("there is no site {}", m.site));
        if (b->company() != kNobody || b->hours_of_work() > 0) return impossible(std::format("site {} is taken", m.site));
        const City::Quote q = city.quote(*b, Work::Restaurant, own.number());
        const bool rents = q.rent > 0 && b->for_rent(), buys = !rents && q.price > 0 && b->for_sale();
        if (!rents && !buys) return impossible(std::format("site {} cannot be rented or bought", m.site));
        const int32_t cost = rents ? q.rent : q.price;
        if (!has(own, cost)) return impossible(too_little(cost, own));
        Restaurant* const r = rivals.take_site(player, *b, q.rent, q.price, buys);
        if (!r) return failed("somebody was faster");
        want_room(*r, m);
        return done(std::format("restaurant {} opened for {}{}; it gets furniture and staff now", mind_number(*r), cost, rents ? " a day" : ""));
    }
    Answer close(const Move& m) {
        constexpr int32_t kProbation = 2;
        Answer a;
        Restaurant* const r = own_restaurant(m.restaurant, a);
        if (!r) return a;
        if (r->pending_change() >= Restaurant::Hold) return impossible("it is being closed already");
        if (r->building()->hours_of_work() > 0) return impossible(busy(*r));
        if (const int32_t days = game().quarter() - r->opened_on(); days < kProbation)
            return impossible(std::format("it is new: wait {} more days", kProbation - days));
        rivals.give_up(*r, false);
        return done("it closes when the last guest has left");
    }
    Answer enlarge(const Move& m) {
        constexpr int32_t kLargest = 2;
        Answer a;
        Restaurant* const r = own_restaurant(m.restaurant, a);
        if (!r) return a;
        if (r->size() >= kLargest) return impossible("it has the largest size");
        if (const std::string why = busy(*r); !why.empty()) return impossible(why);
        const int32_t price = city.extension_cost(Work::Restaurant, r->size());
        if (!has(own, price)) return impossible(too_little(price, own));
        rivals.enlarge(*r);
        return done(std::format("it will be enlarged for {} when the last guest has left", price));
    }
    Answer furnish(const Move& m) {
        Answer a;
        if (!is_style(m.style) || !is_grade(m.grade)) return impossible("there is no such style or grade");
        Restaurant* const r = own_restaurant(m.restaurant, a);
        if (!r) return a;
        if (const std::string why = busy(*r); !why.empty()) return impossible(why);
        const int32_t price = rivals.room_price(*r, {.style = m.style, .grade = m.grade, .oven_grade = m.grade});
        if (!has(own, price)) return impossible(too_little(price, own));
        want_room(*r, m);
        r->furnish_as(m.style, m.grade, m.grade, -1);
        return done(std::format("it will be furnished for about {} when the last guest has left", price));
    }
    Answer set_prices(const Move& m) {
        Answer a;
        if (m.percent < Move::kLeastPercent || m.percent > Move::kMostPercent)
            return impossible(std::format("percent must be {} to {}", Move::kLeastPercent, Move::kMostPercent));
        std::vector<Restaurant*> all;
        if (m.restaurant != -1) {
            all.push_back(own_restaurant(m.restaurant, a));
            if (!all[0]) return a;
        } else for (int32_t i = 0; i < own.restaurants().count; ++i) all.push_back(own.restaurants().at<Restaurant>(i));
        constexpr int32_t kHoursBetween = 24;               // guests take that long to show what they think of it
        const auto hour = int32_t(game().clock().total_hours);
        std::erase_if(all, [&](Restaurant* r) {
            const std::lock_guard l(mind_lock());
            const auto& prices = mind_memory(player).prices;
            const auto found = prices.find(mind_number(*r));
            return found != prices.end() && found->second.next_change > hour;
        });
        if (all.empty()) return impossible("the prices were changed less than a day ago; wait until guests have reacted");
        for (Restaurant* const r : all) {
            {
                const std::lock_guard l(mind_lock());
                MindMemory::Prices& p = mind_memory(player).prices.try_emplace(mind_number(*r), MindMemory::Prices{100, 0, 0, false}).first->second;
                if (p.percent != m.percent) p.next_change = hour + kHoursBetween;
                p.percent = m.percent;
            }
            if (busy(*r).empty()) rivals.set_prices(*r);    // the others get theirs with the furniture
        }
        return done(std::format("the profit on each pizza is {} percent of the usual one", m.percent));
    }
    Answer invent(const Move& m) {
        Answer a;
        if (m.guests < -1 || m.guests >= kGuestGroups) return impossible(std::format("there are no guests {}", m.guests));
        Restaurant* const r = m.restaurant == -1 ? own.restaurants().at<Restaurant>(0) : own_restaurant(m.restaurant, a);
        if (!r) return a;
        int32_t group = m.guests;
        if (group == -1) {                                  // of yesterday, or in the neighbourhood
            int32_t counts[kGuestGroups][kSlots];
            const auto sum = [](const int32_t* row) { int32_t n = 0; for (int i = 0; i < kSlots; ++i) n += row[i]; return n; };
            int32_t most = 0;
            const auto look = [&](auto row_of) {
                for (int g = 0; g < kGuestGroups; ++g) if (const int32_t n = sum(row_of(g)); n > most) { most = n; group = g; }
            };
            look([&](int g) { return r->guests_yesterday()[g]; });
            if (!most) { rivals.count_guests_nearby(*r, counts); look([&](int g) { return counts[g]; }); }
            if (!most) group = 0;
        }
        rivals.add_recipe(player, *r, group);
        return done(std::format("a new pizza is on the menu of all restaurants, {} of {}", own.recipes_on_menu(), Rivals::menu_size(own)));
    }
    Answer advertise(const Move& m) {
        const bool everywhere = m.restaurant == -1;
        Answer a;
        AdCampaign* campaign = nullptr;
        if (everywhere) campaign = own.company_advertising();
        else {
            Restaurant* const r = own_restaurant(m.restaurant, a);
            if (!r) return a;
            if (const std::string why = busy(*r); !why.empty()) return impossible(why);
            campaign = own.advertising_of(r->number());
        }
        if (!campaign) return impossible("there is nothing that could be advertised");
        const int32_t most = everywhere ? Move::kMostForCompany : Move::kMostForRestaurant;
        if (m.money < 0 || m.money > most) return impossible(std::format("money must be 0 to {}", most));
        if (!m.money) {
            campaign->start(false, own.number());
            if (everywhere) for (Restaurant* r : items<Restaurant>(own.restaurants()))
                if (AdCampaign* const a = own.advertising_of(r->number()); a && a->running()) a->start(false, own.number());
            return done(everywhere ? "no more advertising, neither for the company nor for its restaurants" : "no more advertising for this restaurant");
        }
        if (!has(own, m.money)) return impossible(too_little(m.money, own));
        if (everywhere && (own.level() < 3 || own.restaurants().count < 3))
            return impossible("advertising for the whole company needs headquarters of level 3 and 3 restaurants");
        campaign->start(false, own.number());
        rivals.improve_advertising(player, *campaign);      // finds the best words
        campaign->daily_cost() = m.money;
        campaign->start(true, own.number());
        return done(std::format("advertising for {} a day; the effect grows from day to day", m.money));
    }
    Answer put_up_posters(const Move& m) {
        Answer a;
        if (m.posters < 0 || m.posters > Move::kMostPosters) return impossible(std::format("posters must be 0 to {}", Move::kMostPosters));
        Restaurant* const r = own_restaurant(m.restaurant, a);
        if (!r) return a;
        std::vector<AdCampaign*> there;
        for (AdCampaign* c : items<AdCampaign>(own.campaigns())) if (c->kind() == AdCampaign::Kind::Poster && c->restaurant() == r->number())
            there.push_back(c);
        auto count = int32_t(there.size());
        for (; count > m.posters; --count) own.stop_advertising(there[size_t(count - 1)], true);
        if (count < m.posters) {
            const int32_t cost = (m.posters - count) * Move::kPosterMoney;
            if (!has(own, cost)) return impossible(too_little(cost, own));
            for (Building* wall : rivals.poster_walls(*r)) {
                if (count == m.posters) break;
                if (rivals.put_up_poster(player, *wall, r->number())) ++count;
            }
            if (count < m.posters && count == int32_t(there.size())) return failed("there is no free wall near it");
        }
        return done(std::format("{} posters near it now, for {} a day", count, count * Move::kPosterMoney));
    }
    Answer build_headquarters() {
        if (own.headquarters() && own.level()) {
            const int32_t price = city.extension_cost(Work::Headquarters, own.level());
            rivals.extend_headquarters(own, price, price);
            return done(std::format("the headquarters will have level {}, for {}", own.level() + 1, price));
        }
        Building* const site = rivals.cheapest_site(own.number(), city, false);
        if (!site) return failed("no house is for sale now, try it again later");
        const int32_t price = city.quote(*site, Work::Headquarters, own.number()).price;
        if (!has(own, price)) return impossible(too_little(price, own));
        rivals.found_headquarters(own, *site, price);
        return done(std::format("headquarters are being built for {}", price));
    }
    Answer hire() {
        const int32_t before = own.available(int32_t(Role::Gangster));
        const bool found = rivals.hire_crook(own, Role::Gangster);
        return found && own.available(int32_t(Role::Gangster)) > before ? done(std::format("gangsters now: {}", before + 1))
            : failed("no gangster looks for work now, try it again later");
    }
    Answer train() {
        const int32_t price = own.gangster_training_price();
        if (!own.pay(Expense::Crime, float(price), true, kAll)) return impossible(too_little(price, own));
        own.train_gangsters();
        return done(std::format("the gangsters have level {} now", own.gangster_level()));
    }
    Answer build_police() {
        Building* const site = rivals.best_police_site(player, city);
        if (!site) return failed("no house near your restaurants is for sale now");
        const int32_t price = city.quote(*site, Work::PoliceStation, own.number()).price;
        if (!price || !rivals.build_police_station(own, *site, price)) return impossible(too_little(price, own));
        return done(std::format("a police station is being built for {}", price));
    }
    Answer bribe(const Move& m) {
        if (m.money < 0 || m.money > Move::kMostForMayor) return impossible(std::format("money must be 0 to {}", Move::kMostForMayor));
        const int32_t before = int32_t(city.mayor_donations()[own.number()]);
        if (m.money <= before) {
            city.donate_to_mayor(own.number(), uint32_t(m.money));
            if (!m.money) city.mayor_favour()[own.number()] = 0;
        } else if (!rivals.raise_donation(player, m.money - before)) return impossible(too_little(m.money - before, own));
        const bool is_best = city.best_sponsor() == own.number();
        return done(std::format("the mayor gets {} a day{}", m.money, m.money ? is_best ? "; nobody gives more" : "; somebody gives more" : ""));
    }
    static std::string why_nothing(Move::Sabotage s) {
        switch (s) {
        using enum Move::Sabotage;
        case Inspection: return "nothing is wrong there, or no official has time";
        case Punk: case Graffiti: return "no punk is free, some are there already, or the guards drove them away";
        case Cockroaches: case Woodworms: case Rats: case StinkBomb:
            return "no courier of yours has time; one is looked for when there are too few, try it again later";
        case Kidnapping: return "nobody worth it ends his work soon, or no gangster has time; try it at another hour";
        default: return "too few of your people have time, two gangsters and a courier are needed";
        }
    }
    Answer sabotage(const Move& move) {
        const auto kind = int32_t(move.sabotage);
        if (kind < 0 || kind >= Move::kSabotages) return impossible("there is no such sabotage");
        Restaurant* const r = restaurant_with_mind_number(move.restaurant);
        if (!r) return impossible(std::format("there is no restaurant {}", move.restaurant));
        if (r->company() == own.number()) return impossible("that is your own restaurant");
        if (own.protects()[r->company()]) return impossible("that company pays you for protection");
        if (const std::string why = rivals.why_not(player, move.sabotage); !why.empty()) return impossible(why);
        if (!busy(*r).empty()) return impossible("that restaurant is closed now");
        const bool only_with_reserve = move.sabotage == Move::Sabotage::Kidnapping || move.sabotage == Move::Sabotage::DestroyRestaurant
            || move.sabotage == Move::Sabotage::DestroyHeadquarters;
        int32_t needed = rivals.price_of(own, *r, move.sabotage);
        if (only_with_reserve) needed = rivals.cash_wanted(own, needed) + 1;
        if (!has(own, needed)) return impossible(too_little(needed, own));
        if (move.sabotage == Move::Sabotage::DestroyHeadquarters && !game().company_or_none(r->company())->headquarters())
            return impossible("that company has no headquarters");

        const int32_t couriers = own.available(int32_t(Role::Courier));
        struct Seen { int32_t annoyances, gangsters, couriers; };
        const auto look = [&] { return Seen{own.annoyances(), own.idle(Role::Gangster), own.idle(Role::Courier)}; };
        const Seen before = look();
        const int32_t result = rivals.commit(own, *r, move.sabotage);
        const Seen after = look();
        rival.next_annoyance() = now() + (result == Rivals::kSucceeded ? rivals.hours_between_annoyances(player) : 1);
        switch (result) {
        case Rivals::kSucceeded: break;
        case Rivals::kNoMoney: return failed(too_little(needed, own));
        default: return failed(why_nothing(move.sabotage));
        }
        bool happened = after.annoyances > before.annoyances;
        if (move.sabotage == Move::Sabotage::Extortion) happened = after.gangsters < before.gangsters;
        else if (move.sabotage == Move::Sabotage::Kidnapping) happened = true;
        else if (only_with_reserve) {
            happened = after.couriers < before.couriers;
            if (!happened && couriers < 2) return failed("a courier was looked for first: two are needed. Try it again");
        }
        if (!happened) return failed("it came to nothing");
        if (!only_with_reserve || move.sabotage == Move::Sabotage::Kidnapping) rivals.change_anger(player, -3);
        return done("your people are on their way");
    }
    Answer wait(const Move& m) {
        if (m.hours < 1 || m.hours > Move::kMostHours) return impossible(std::format("hours must be 1 to {}", Move::kMostHours));
        const std::lock_guard l(mind_lock());
        mind_memory(player).waits_until = now() + m.hours;
        return done(std::format("nothing new for {} hours", m.hours));
    }
    Answer make(const Move& m) {
        if (const auto kind = int32_t(m.kind); kind < 0 || kind >= Move::kKinds) return impossible("there is no such move");
        if (const std::string why = rivals.why_not(player, m.kind); !why.empty()) return impossible(why);
        switch (m.kind) {
        using enum Move::Kind;
        case OpenRestaurant: return open(m);
        case CloseRestaurant: return close(m);
        case Enlarge: return enlarge(m);
        case Furnish: return furnish(m);
        case SetPrices: return set_prices(m);
        case InventRecipe: return invent(m);
        case Advertise: return advertise(m);
        case PutUpPosters: return put_up_posters(m);
        case BuildHeadquarters: return build_headquarters();
        case HireGangster: return hire();
        case TrainGangsters: return train();
        case BuildPoliceStation: return build_police();
        case BribeMayor: return bribe(m);
        case Sabotage: return sabotage(m);
        case Wait: return wait(m);
        }
        return impossible("there is no such move");
    }
};
} // namespace

MoveResult Rivals::make_move(int32_t player, const Move& m) {
    Answer a = Mover{*this, player}.make(m);
    return {m, a.kind, std::move(a.reason)};
}

// What stands against any move of this kind.
std::string Rivals::why_not(int32_t player, Move::Kind kind) {
    Rival& self = rival(player);
    Company& own = *self.company();
    City& city = game().played_city();
    const int32_t restaurants = own.restaurants().count;
    switch (kind) {
    using enum Move::Kind;
    case OpenRestaurant: return restaurants >= kMostRestaurants ? std::format("{} restaurants are the most", kMostRestaurants) : "";
    case CloseRestaurant: {
        // A restaurant waiting for the last guest to leave is still on the company's list.
        int remaining = 0;
        for (Restaurant* r : items<Restaurant>(own.restaurants()))
            if (r->pending_change() < Restaurant::Hold && ++remaining == 2) return {};
        return "without a restaurant you earn nothing; open another one first";
    }
    case Furnish: case SetPrices: return restaurants ? "" : "there is no restaurant yet";
    case Enlarge: return !restaurants ? "there is no restaurant yet" : own.level() < 1 ? needs_level(1, own) : "";
    case InventRecipe:
        if (!restaurants) return "there is no restaurant yet";
        return own.recipes_on_menu() >= menu_size(own) ? std::format("the menu is full: {} pizzas", menu_size(own)) : "";
    case Advertise: return !restaurants ? "there is no restaurant yet" : own.level() < 1 ? needs_level(1, own) : "";
    case PutUpPosters: return !restaurants ? "there is no restaurant yet" : own.level() < 2 ? needs_level(2, own) : "";
    case BuildHeadquarters: {
        const int32_t level = own.level(), most = city_work_ports().settings().most_headquarters;
        if (own.headquarters() && own.headquarters()->hours_of_work())
            return std::format("the headquarters are being built, wait {} hours", own.headquarters()->hours_of_work());
        if (level >= most) return std::format("level {} is the highest", most);
        if (!own.headquarters() || !level) return "";
        const int32_t price = city.extension_cost(Work::Headquarters, level);
        return has(own, price) ? "" : too_little(price, own);
    }
    case HireGangster: {
        const int32_t price = whole(crook_price(own, Role::Gangster));
        if (!own.most_staff(Role::Gangster)) return needs_level(5, own);
        if (own.available(int32_t(Role::Gangster)) + 1 >= most_crooks(own, Role::Gangster))
            return "there are enough gangsters now; an angrier boss would find more";
        return has(own, price) ? "" : too_little(price, own);
    }
    case TrainGangsters: {
        const int32_t price = own.gangster_training_price();
        if (price < 0) return own.gangster_level() >= Company::kMostLevel ? "the gangsters have the highest level" : needs_level(own.gangster_level() + 4, own);
        return has(own, price) ? "" : too_little(price, own);
    }
    case BuildPoliceStation:
        if (!restaurants) return "there is no restaurant yet";
        return city.count(BuildingType::Police) >= kMostStations ? std::format("the city has {} police stations, more are not allowed", kMostStations) : "";
    case BribeMayor: case Wait: return "";
    case Sabotage:
        if (own.level() < 1) return needs_level(1, own);
        return now() < self.next_annoyance() ? std::format("too early after the last one, wait {} hours", self.next_annoyance() - now()) : "";
    }
    return "there is no such move";
}
std::string Rivals::why_not(int32_t player, Move::Sabotage s) {
    Company& own = *rival(player).company();
    if (const int32_t level = level_for(s); own.level() < level) return needs_level(level, own);
    if (s == Move::Sabotage::Extortion || s == Move::Sabotage::Kidnapping) return own.find_idle(Role::Gangster) ? "" : "no gangster of yours has time";
    return "";
}
} // namespace pc2::sim
