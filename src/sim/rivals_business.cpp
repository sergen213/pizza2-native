#include <algorithm>
#include <array>
#include <iterator>
#include <numeric>
#include "sim/advertising.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/new_list.h"
#include "sim/recipe.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNobody = -1, kNoGroup = -1;
} // namespace

// Money for the mayor: 17 percent of the average profits, while somebody else gives more.
bool Rivals::bribe_mayor(int32_t player) {
    constexpr int32_t kPercent = 17, kStep = 5'000, kDays = 4;
    Rival& r = rival(player);
    City& city = game().city();
    RivalPorts& ports = rival_ports();
    int32_t profits = 0;
    for (int32_t i = 0, count = r.company()->restaurants().count; i < count; ++i) {
        Restaurant* const place = restaurant(player, i, true);
        int32_t sum, each[kDays];
        if (!place) continue;
        if (const int32_t days = last_profits(*place, sum, each, kDays); days > 0) profits += sum / days;
    }
    const int32_t limit = profits > 0 ? profits * kPercent / 100 : 0;
    const int32_t company = r.company_number(), now = int32_t(city.mayor_donations()[company]);
    if (now > limit) {
        ports.donate_to_mayor(city, company, 0);
        city.mayor_favour()[company] = 0;
        return false;
    }
    if (ports.best_sponsor(city) == company) return true;
    if (now + kStep > limit || !ports.pay(*r.company(), CompanyExpense::Mayor, float(kStep), true)) return false;
    ports.donate_to_mayor(city, company, uint32_t(now + kStep));
    return true;
}

void Rivals::count_guests_nearby(Restaurant& r, int32_t (&counts)[kGuestTypes][kSlots]) {
    std::fill_n(&counts[0][0], kGuestTypes * kSlots, 0);
    City* const city = game().cities().at<City>(r.city());
    if (city && r.building()) rival_ports().guests_by_day(*city, *r.building(), counts);
}
// The style of furniture that people of the neighbourhood like best.
int32_t Rivals::favourite_style(Restaurant& r) {
    constexpr int kStyles = 4;
    City& city = game().city(r.city());
    int32_t guests[kGuestTypes][kSlots];
    count_guests_nearby(r, guests);
    std::array<int32_t, kStyles> likes{};
    for (int group = 0; group < kGuestTypes; ++group) {
        const int32_t count = std::accumulate(std::begin(guests[group]), std::end(guests[group]), 0);
        for (int style = 0; style < kStyles; ++style) likes[size_t(style)] += city.furniture_taste(style)[group] * count;
    }
    return r.style() = int32_t(std::ranges::max_element(likes) - likes.begin());
}
// Music for yesterday's guests, or for everybody in the city.
void Rivals::choose_music(Restaurant& r, SlotReport* reports) {
    constexpr int kMusics = 9;
    constexpr int32_t kUnknownGuests = 8;       // the last one, when there are no guests at all
    Game& g = game();
    City& city = g.city(r.city());
    int32_t guests[kGuestTypes]{};
    if (reports) {
        for (int i = 0; i < kSlots; ++i) for (int group = 0; group < kGuestTypes; ++group) guests[group] += reports[i].guests_by_type[group];
    } else for (int32_t i = 0, count = g.persons().count; i < count; ++i) {
        Person* const p = g.persons().at<Person>(i);
        if (p && p->city() == r.city() && p->group() >= 0 && p->group() < kGuestTypes) ++guests[p->group()];
    }
    int32_t best = kUnknownGuests;
    if (std::accumulate(std::begin(guests), std::end(guests), 0)) {
        int32_t most = 0;
        for (int music = 0; music < kMusics; ++music) {
            const int32_t likes = std::inner_product(std::begin(guests), std::end(guests), city.music_taste(music), 0);
            if (music == 0 || likes > most) { most = likes; best = music; }
        }
    }
    if (r.music() == best) return;
    r.music() = best;
    rival_ports().choose_music();
}

// Moves the extra charge until four fifths of the guests are satisfied.
bool Rivals::set_prices(Restaurant& r) {
    constexpr int32_t kLeastPercent = 50, kMostPercent = 150, kMostExtra = 99, kUsualExtra = 10, kFirstStep = 16;
    constexpr int32_t kGood = 50, kBad = 30;
    int32_t extra = r.price_extra();
    if (r.price_percent() < kLeastPercent || r.price_percent() > kMostPercent) {
        r.price_percent() = int32_t(random().in_range(kLeastPercent, kMostPercent));
        r.menu_rated() = 0;
    }
    int32_t guests[kGuestTypes];
    std::copy_n(game().city(r.city()).population(), kGuestTypes, guests);
    for (const SlotReport& s : r.reports()) for (int group = 0; group < kGuestTypes; ++group) guests[group] += s.guests_by_type[group];
    const int32_t wanted = std::accumulate(std::begin(guests), std::end(guests), 0) * 4 / 5;
    int32_t step = kFirstStep, direction = 0;
    do {
        int32_t satisfied = 0;
        for (int32_t group = 0; group < kGuestTypes; ++group) {
            const int32_t rating = rival_ports().rating(r, group);
            if (rating >= kGood) satisfied += guests[group];
            else if (rating > kBad) satisfied += (rating - kBad) * guests[group] / (kGood - kBad);
        }
        if (satisfied == wanted) return true;
        const int32_t now = satisfied > wanted ? 1 : -1;
        if (direction == -now) step >>= 1;
        direction = now;
        extra += direction * step;
        if (extra < 0 || extra > kMostExtra) {
            r.price_extra() = kUsualExtra;
            r.menu_rated() = 0;
            return true;
        }
        r.price_extra() = extra;
        r.menu_rated() = 0;
    } while (step > 1);
    return true;
}

namespace {
constexpr int32_t kTooFew = 2;                  // recipes for a group of guests
int32_t menu_size(Company& c) { return std::min(c.restaurants().count + 16, 20); }
Recipe* invent(Company& c, int32_t company, int32_t group, int32_t city) {
    RivalPorts& ports = rival_ports();
    auto* const r = static_cast<Recipe*>(host().allocate(Recipe::kBytes));
    ports.invent(r, company, group, city);
    Game& g = game();
    const auto* const place = std::find(g.companies(), g.companies() + Game::kCompanies, Ptr<Company>(&c));
    ports.name_after_ingredient(*r, place == g.companies() + Game::kCompanies ? kNobody : int32_t(place - g.companies()));
    return r;
}
} // namespace

// First a pizza of its own for every restaurant, then more for the group that has the fewest.
Outcome Rivals::invent_recipe(int32_t player, Restaurant& place) {
    constexpr int32_t kBigShots = 5;
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    if (!place.own_pizza()) {
        step_aside(true);
        Recipe* const r = invent(c, place.company(), kBigShots, place.city());
        r->target_group() = kBigShots;
        step_aside(false);
        c.recipes().add(r);
        ports.set_own_pizza(place, *r);
        return Outcome::GoOn;
    }
    const int32_t group = ports.rarest_group(c, kTooFew);
    if (group == kNoGroup || ports.recipes_on_menu(c) >= menu_size(c)) {
        place.warnings() &= 0xff & ~Restaurant::OwnPizzaChecked;    // together with the higher ones, which are not used
        return Outcome::Done;
    }
    step_aside(true);
    Recipe* const r = invent(c, place.company(), group, place.city());
    r->target_group() = group;
    step_aside(false);
    c.recipes().add(r);
    ports.put_on_menu(c, *r, true);
    return Outcome::GoOn;
}
// The same as a service for the user, who pays for it.
Outcome Rivals::invent_missing_recipe(int32_t player) {
    constexpr float kPrice = 500;
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    const int32_t group = ports.rarest_group(c, kTooFew);
    if (group == kNoGroup || ports.recipes_on_menu(c) >= menu_size(c)) return Outcome::Done;
    Recipe* const r = invent(c, c.number(), group, game().current_city());
    r->target_group() = group;
    c.recipes().add(r);
    ports.pay(c, CompanyExpense::Planning, kPrice, false);
    return Outcome::GoOn;
}

// One recipe for each group, and any others until there are eight.
bool Rivals::choose_menu(int32_t player) {
    constexpr int32_t kGroups = 7, kLeast = 8;
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    const int32_t count = c.recipes().count;
    if (!count) return true;
    for (int32_t i = 0; i < count; ++i) ports.put_on_menu(c, *c.recipes().at<Recipe>(i), false);
    for (int32_t group = 0; group < kGroups; ++group) if (Recipe* const r = ports.best_unused_for(c, group)) ports.put_on_menu(c, *r, true);
    int32_t missing = kLeast - ports.recipes_on_menu(c);
    for (int32_t i = 0; i < count && missing > 0; ++i) {
        Recipe& r = *c.recipes().at<Recipe>(i);
        if (r.on_menu()) continue;
        ports.put_on_menu(c, r, true);
        --missing;
    }
    return true;
}
bool Rivals::review_menu(int32_t player) {
    constexpr int32_t kMostQuarters = 99;       // that a recipe remembers
    Rival& rival = this->rival(player);
    Company& c = *rival.company();
    RivalPorts& ports = rival_ports();
    ports.forget_sales(c);
    int32_t quarter = game().quarter();
    for (int32_t i = 0; i < ports.recipes_on_menu(c); ++i) {
        Recipe& r = *ports.recipe_on_menu(c, i);
        quarter = std::min(quarter, kMostQuarters);
        r.recently_sold() += truncate(ports.profit_of(r, quarter - 1));
    }
    if (rival.automatic() & Company::kInventsRecipes) {
        const WorkList slow(ports.slow_sellers(c));
        for (int32_t i = 0; i < slow->count; ++i)
            if (Recipe& r = *slow->at<Recipe>(i); ports.uses(c, r)) ports.put_on_menu(c, r, false);
    }
    return true;
}
bool Rivals::review_menu_daily(int32_t player) {
    constexpr int32_t kDay = 24;
    int32_t& next = rival(player).menu_review();
    const int32_t now = int32_t(game().clock().total_hours);
    if (now >= next) { next = now + kDay; review_menu(player); }
    return true;
}
void Rivals::remove_unused_recipes() {
    if (game().view() == Game::View::Results) return;
    for (int32_t player = 0; player < kPlayers; ++player) {
        Rival& r = rival(player);
        if (!r.exists() || !r.is_computer()) continue;
        Company& c = *r.company();
        for (int32_t i = c.recipes().count; i-- > 0;)
            if (Recipe& recipe = *c.recipes().at<Recipe>(i); !rival_ports().uses(c, recipe)) rival_ports().remove_recipe(c, recipe);
    }
}

// Repairs everywhere, and solves one problem.
Outcome Rivals::check_restaurants(int32_t player) {
    constexpr int32_t kWorn = 34;
    const int32_t count = rival(player).company()->restaurants().count;
    RivalPorts& ports = rival_ports();
    fight_vermin(player);
    for (int32_t i = 0; i < count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (r && r->building() && !ports.count_visitors(*r->building(), Role::Thug)) ports.repair_all(*r, kWorn);
    }
    for (int32_t i = 0; i < count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (!r || r->pending_change()) continue;
        const int32_t w = r->warnings();
        if (w & Restaurant::StaffMissing) improve_staff(*r);
        else if (w & Restaurant::OwnPizzaChecked) invent_recipe(player, *r);
        else if (w & Restaurant::PizzaMissing) set_prices(*r);
        else if (w & Restaurant::EquipmentMissing) furnish(player, *r, {});
        else continue;
        break;
    }
    review_menu_daily(player);
    return Outcome::Done;
}
void Rivals::fight_vermin(int32_t player) {
    constexpr double kRich = 30'000;            // then with the better method
    RivalPorts& ports = rival_ports();
    Company& c = *rival(player).company();
    for (int32_t i = 0; i < c.restaurants().count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (!r || ports.count_vermin(*r) <= 0 || ports.count_visitors(*r->building(), Role::Exterminator) > 0) continue;
        const int32_t method = c.cash() > kRich ? 2 : 1;
        if (ports.on_the_way(Job(method), Role::Exterminator, *r->building(), kNobody) <= 0) ports.send_exterminators(game().city(r->city()), method, *r);
    }
}

// Every hour of a restaurant; does something when a whole day has been reported.
void Rivals::work_hour(Restaurant& r) {
    constexpr float kStaffPrice = 750, kPricesPrice = 350;
    constexpr int kLeastHours = 3;
    RivalPorts& ports = rival_ports();
    Company& c = *game().company(r.company());
    DayReport day;
    std::ranges::copy(r.reports(), day);
    if (!rival_of(c).is_computer()) {           // the user can buy the same service
        if (r.computer_plans() & Restaurant::kPlansStaff) { plan_shifts(r, day); ports.pay(c, CompanyExpense::Planning, kStaffPrice, false); }
        if (r.computer_plans() & Restaurant::kPlansPrices) { set_prices(r); ports.pay(c, CompanyExpense::Planning, kPricesPrice, false); }
        ports.forget_reports(r);
        return;
    }
    if (24 - std::count(r.open_hours(), r.open_hours() + 24, 0) < kLeastHours) return;
    for (int i = 0; i < kSlots; ++i) if (!day[i].complete && r.open_hours()[i * 3]) return;
    plan_shifts(r, day);
    enlarge_if_crowded(r);
    choose_music(r, day);
    enlarge_if_worthwhile(r, day);
    ports.forget_reports(r);
    if (ports.expel_killers(r)) set_prices(r);
}

Outcome Rivals::advertise(int32_t player) {
    put_up_posters(player);
    Company& c = *rival(player).company();
    if (rival_ports().level(c) < 1) return Outcome::Done;
    for (int32_t i = 0, count = c.advertising().count; i < count; ++i) improve_advertising(player, *c.advertising().at<Advertising>(i));
    share_advertising_money(player);
    return Outcome::Done;
}
namespace {
constexpr int32_t kCompanyAdvertising = 10'000, kRestaurantAdvertising = 5'000, kPoster = 3'500;    // most money for a day
}
// Tries every slogan, means and competitor and keeps what has most effect.
bool Rivals::improve_advertising(int32_t player, Advertising& a) {
    constexpr int32_t kLeastLevel = 3, kLeastRestaurants = 3, kSlogans = 12, kMeans = 4;
    Company& c = *rival(player).company();
    const int32_t company = rival(player).company_number();
    RivalPorts& ports = rival_ports();
    if (a.kind() != Advertising::Kind::Poster) ports.stop(c, a);
    switch (a.kind()) {
    case Advertising::Kind::Company:
        if (ports.level(c) < kLeastLevel || c.restaurants().count < kLeastRestaurants) return false;
        a.daily_cost() = kCompanyAdvertising;
        break;
    case Advertising::Kind::Restaurant: a.daily_cost() = kRestaurantAdvertising; break;
    case Advertising::Kind::Poster: a.daily_cost() = kPoster; break;
    }
    // The ingredient on which the menu depends most.
    if (c.recipes().count > 0) {
        Game& g = game();
        int32_t value[Game::kIngredients]{};
        for (int32_t i = 0; i < c.recipes().count; ++i) {
            Recipe* const r = c.recipes().at<Recipe>(i);
            if (!r || !r->on_menu()) continue;
            for (int n = 0; n < Game::kIngredients; ++n) if (r->amounts()[n] > 0) value[n] += truncate(g.ingredients()[n]->price()) * r->amounts()[n];
        }
        const auto* const dearest = std::ranges::max_element(value);
        if (*dearest > 0) a.ingredient() = int32_t(dearest - value) + 1;
    }
    a.slogan() = 0;
    a.means() = 0;
    a.against() = kNobody;
    const auto effect = [&] { return ports.effect(a, company); };
    int32_t now = effect(), gain = 0, best = 0;
    // The comparison starts anew whenever the best gain so far is 0.
    const auto compare = [&](int32_t choice) { if (const int32_t g = effect() - now; !gain || g > gain) { gain = g; best = choice; } };
    for (int32_t slogan = 1; slogan <= kSlogans; ++slogan) { a.slogan() = slogan; compare(slogan); }
    a.slogan() = gain > 0 ? best : 0;
    if (gain > 0) now += gain;
    for (int32_t i = 0; i < kMeans; ++i) {
        const int32_t before = a.means();
        a.means() = before | 1 << i;
        if (const int32_t g = effect() - now; g > 0) now += g;
        else a.means() = before;
    }
    gain = best = 0;
    for (int32_t i = 0, count = game().company_count(); i < count; ++i) {
        if (i == company) continue;
        a.against() = i;
        compare(i);
    }
    a.against() = gain > 0 ? best : kNobody;
    return true;
}
// Divides a part of the profit among company and restaurants, by effect.
void Rivals::share_advertising_money(int32_t player) {
    constexpr int kMost = 41;                   // one for the company, for each of 20 restaurants, and posters
    constexpr double kShareOfCash = 0.05;
    constexpr int32_t kLeastEffect = 41;
    struct Entry { Advertising* a; int32_t effect, value, most; bool settled; };
    Entry entries[kMost];
    Company& c = *rival(player).company();
    const int32_t company = rival(player).company_number();
    RivalPorts& ports = rival_ports();
    int32_t money = truncate(ports.profit_of_last_year(c)) >> 5;
    money += truncate(c.cash() * kShareOfCash);
    const int32_t count = c.advertising().count;
    int32_t sum = 0;
    for (int32_t i = 0; i < count; ++i) {
        Entry& e = entries[i];
        Advertising& a = *c.advertising().at<Advertising>(i);
        e = {&a, 0, 0, 0, true};
        if (a.kind() == Advertising::Kind::Poster) continue;
        const bool everywhere = a.kind() == Advertising::Kind::Company;
        e.most = a.daily_cost() = everywhere ? kCompanyAdvertising : kRestaurantAdvertising;
        e.effect = ports.effect(a, company);
        if (e.effect < kLeastEffect) ports.set_running(a, false, company);
        else { e.settled = false; e.value = e.effect * (everywhere ? c.restaurants().count : 1); }
        sum += e.value;
    }
    do {                                        // once even without money: then it stops
        Entry* best = nullptr;
        for (int32_t i = 0; i < count; ++i) if (!entries[i].settled && (!best || entries[i].value > best->value)) best = &entries[i];
        if (!best) return;
        best->settled = true;
        // Advertising for the company replaces that for restaurants with less effect. Their share is still counted out below.
        if (best->a->kind() == Advertising::Kind::Company)
            for (int32_t i = 0; i < count; ++i) if (!entries[i].settled && entries[i].effect <= best->effect) { entries[i].settled = true; sum -= entries[i].value; }
        if (sum < 1) return;
        const int32_t share = std::min(best->value * money / sum, best->most);
        best->a->daily_cost() = share;
        ports.set_running(*best->a, share > 0, company);
        money -= share;
        sum -= best->value;
    } while (money > 0);
}

void Rivals::put_up_posters(int32_t player) {
    constexpr double kNear = 0.8, kNearEnoughForFreeOnes = 0.9;
    constexpr int32_t kMore = 75;
    City& city = game().city();
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    if (ports.level(c) < 2) return;
    for (int32_t i = 0, count = c.restaurants().count; i < count; ++i) {
        Restaurant& r = *c.restaurants().at<Restaurant>(i);
        const double reach = ports.radius(*r.building()) + kMore;
        for (int32_t n = 0, walls = ports.count_nearby(r); n < walls; ++n) {
            const NearbyBuilding& b = *r.rivals()->at<NearbyBuilding>(n);
            Building& wall = *city.buildings().at<Building>(b.building);
            if (wall.type() != BuildingType::Poster) continue;
            if (reach * kNear > b.distance && wall.company() >= 0) put_up_poster(player, wall, r.number());
            if (reach * kNearEnoughForFreeOnes > b.distance && wall.company() == kNobody) put_up_poster(player, wall, r.number());
        }
    }
}
// On a free wall, or in the place of the user's poster.
bool Rivals::put_up_poster(int32_t player, Building& wall, int32_t restaurant) {
    constexpr int32_t kAnger = 20, kRadius = 75;
    constexpr float kTimes = 10;                // the daily costs of the old poster
    Game& g = game();
    Company& c = *rival(player).company();
    RivalPorts& ports = rival_ports();
    if (wall.company() != kNobody) {
        if (wall.company() == rival(player).company_number()) return true;
        if (wall.company() != g.own_player_company()) return false;
        Company& owner = *g.company(wall.company());
        Advertising& old = *ports.poster_on(owner, wall);
        if (!ports.pay(c, CompanyExpense::Crime, float(old.daily_cost() * kTimes), true)) return false;
        change_anger(player, kAnger);
        ports.stop(owner, old);
    }
    City& city = g.city(wall.city());
    Advertising* a = ports.poster_on(c, wall);
    if (!a) {
        a = static_cast<Advertising*>(host().allocate(Advertising::kBytes));
        ports.create(a, int32_t(Advertising::Kind::Poster));
        a->place() = wall.place();
        a->restaurant() = restaurant;
    }
    improve_advertising(player, *a);
    Influence* const influence = wall.influence().get();
    a->daily_cost() = kPoster;
    ports.set_running(*a, true, rival(player).company_number());
    c.advertising().add(a);                     // a second time when it was there already
    ports.set_owner(city, wall, rival(player).company_number());
    ports.show_poster(city, wall, c);
    influence->base() = kRadius;
    if (g.shown_building().get() == &wall && ports.city_map_is_open()) ports.shown_building_changed();
    return true;
}
} // namespace pc2::sim
