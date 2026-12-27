// What computer players do for their business: menus, prices, guests, advertising and the mayor.
#include <algorithm>
#include <array>
#include <iterator>
#include <numeric>
#include "sim/ad_campaign.h"
#include "sim/building.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/new_list.h"
#include "sim/recipe.h"
#include "sim/rival_mind_state.h"
#include "sim/rivals.h"
#include "sim/rounding.h"
#include "sim/sound.h"
#include "sim/window_events.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNobody = -1, kNoGroup = -1;
} // namespace

// Money for the mayor: 17 percent of the average profits, while somebody else gives more.
bool Rivals::bribe_mayor(int32_t player) {
    constexpr int32_t kPercent = 17, kStep = 5'000, kDays = 4;
    Rival& r = rival(player);
    City& city = game().played_city();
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
        city.donate_to_mayor(company, 0);
        city.mayor_favour()[company] = 0;
        return false;
    }
    if (city.best_sponsor() == company) return true;
    return now + kStep <= limit && raise_donation(player, kStep);
}
bool Rivals::raise_donation(int32_t player, int32_t step) {
    City& city = game().played_city();
    const int32_t company = rival(player).company_number(), now = int32_t(city.mayor_donations()[company]);
    if (!rival(player).company()->pay(Expense::MayorDonation, float(step), true, kAll)) return false;
    city.donate_to_mayor(company, uint32_t(now + step));
    return true;
}

void Rivals::count_guests_nearby(Restaurant& r, int32_t (&counts)[kGuestGroups][kSlots]) {
    std::fill_n(&counts[0][0], kGuestGroups * kSlots, 0);
    City* const city = game().cities().at<City>(r.city());
    if (city && r.building()) city->guests_by_day(*r.building(), counts);
}
// The style of furniture that people of the neighbourhood like best.
int32_t Rivals::favourite_style(Restaurant& r) {
    constexpr int kInCityFiles[kStyles] = {0, 2, 1, 3};     // the cities have the styles in another order
    City& city = *game().city(r.city());
    int32_t guests[kGuestGroups][kSlots];
    count_guests_nearby(r, guests);
    std::array<int32_t, kStyles> likes{};
    for (int group = 0; group < kGuestGroups; ++group) {
        const int32_t count = std::accumulate(std::begin(guests[group]), std::end(guests[group]), 0);
        for (int style = 0; style < kStyles; ++style) likes[size_t(style)] += city.furniture_taste(kInCityFiles[style])[group] * count;
    }
    return r.style() = int32_t(std::ranges::max_element(likes) - likes.begin());
}
// Music for yesterday's guests, or for everybody in the city.
void Rivals::choose_music(Restaurant& r, SlotReport* reports) {
    constexpr int kMusics = 9;
    constexpr int32_t kUnknownGuests = 8;       // the last one, when there are no guests at all
    Game& g = game();
    City& city = *g.city(r.city());
    int32_t guests[kGuestGroups]{};
    if (reports) {
        for (int i = 0; i < kSlots; ++i) for (int group = 0; group < kGuestGroups; ++group) guests[group] += reports[i].guests_by_type[group];
    } else for (int32_t i = 0, count = g.people().count; i < count; ++i) {
        Person* const p = g.people().at<Person>(i);
        if (p && p->city() == r.city() && p->guest_group() >= 0 && p->guest_group() < kGuestGroups) ++guests[p->guest_group()];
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
    window_ports().sound().choose_music();
}

// Moves the extra charge until four fifths of the guests are satisfied.
bool Rivals::set_prices(Restaurant& restaurant) {
    const MindPrices scaled(restaurant);
    constexpr int32_t kLeastPercent = 50, kMostPercent = 150, kMostExtra = 99, kUsualExtra = 10, kFirstStep = 16;
    constexpr int32_t kGood = 50, kBad = 30;
    int32_t extra = restaurant.margin_fixed();
    if (restaurant.margin_percent() < kLeastPercent || restaurant.margin_percent() > kMostPercent) {
        restaurant.margin_percent() = int32_t(random().in_range(kLeastPercent, kMostPercent));
        restaurant.menu_rated() = 0;
    }
    int32_t guests[kGuestGroups];
    std::copy_n(game().city(restaurant.city())->share(), kGuestGroups, guests);
    for (const SlotReport& s : std::span(restaurant.reports(), kSlots)) for (int group = 0; group < kGuestGroups; ++group)
        guests[group] += s.guests_by_type[group];
    const int32_t wanted = std::accumulate(std::begin(guests), std::end(guests), 0) * 4 / 5;
    int32_t step = kFirstStep, direction = 0;
    do {
        int32_t satisfied = 0;
        for (int32_t group = 0; group < kGuestGroups; ++group) {
            const int32_t rating = restaurant.rating(group, false);
            if (rating >= kGood) satisfied += guests[group];
            else if (rating > kBad) satisfied += (rating - kBad) * guests[group] / (kGood - kBad);
        }
        if (satisfied == wanted) return true;
        const int32_t now = satisfied > wanted ? 1 : -1;
        if (direction == -now) step >>= 1;
        direction = now;
        extra += direction * step;
        if (extra < 0 || extra > kMostExtra) {
            restaurant.margin_fixed() = kUsualExtra;
            restaurant.menu_rated() = 0;
            return true;
        }
        restaurant.margin_fixed() = extra;
        restaurant.menu_rated() = 0;
    } while (step > 1);
    return true;
}

namespace {
constexpr int32_t kTooFew = 2;                  // recipes for a group of guests
Recipe* invent(Company& c, int32_t company, int32_t group, int32_t city) {
    auto* const r = static_cast<Recipe*>(host().allocate(Recipe::kBytes));
    r->invent(company, group, 2, city, Recipe::Unknown);
    Game& g = game();
    int32_t place = 0;
    while (place < kCompanies && g.company(place).get() != &c) ++place;
    r->name_after_main_ingredient(place < kCompanies ? place : kNobody);
    return r;
}
} // namespace

static constexpr int32_t kPizzasWithoutRestaurant = 16, kMostPizzas = 20;
int32_t Rivals::menu_size(Company& c) { return std::min(c.restaurants().count + kPizzasWithoutRestaurant, kMostPizzas); }

// First a pizza of its own for every restaurant, then more for the group that has the fewest.
Outcome Rivals::invent_recipe(int32_t player, Restaurant& place) {
    constexpr int32_t kBigShots = 5;
    Company& c = *rival(player).company();
    if (!place.own_pizza()) {
        step_aside(true);
        Recipe* const r = invent(c, place.company(), kBigShots, place.city());
        r->target_group() = kBigShots;
        step_aside(false);
        c.recipes().add(r);
        place.set_own_pizza(r);
        return Outcome::GoOn;
    }
    const int32_t group = c.rarest_group(kTooFew);
    if (group == kNoGroup || c.recipes_on_menu() >= menu_size(c)) {
        place.warnings() &= 0xff & ~Restaurant::OwnPizzaChecked;    // together with the higher ones, which are not used
        return Outcome::Done;
    }
    add_recipe(player, place, group);
    return Outcome::GoOn;
}
Recipe& Rivals::add_recipe(int32_t player, Restaurant& place, int32_t group) {
    Company& c = *rival(player).company();
    step_aside(true);
    Recipe* const r = invent(c, place.company(), group, place.city());
    r->target_group() = group;
    step_aside(false);
    c.recipes().add(r);
    c.put_on_menu(r, true);
    return *r;
}
// The same as a service for the user, who pays for it.
Outcome Rivals::invent_missing_recipe(int32_t player) {
    constexpr float kPrice = 500;
    Company& c = *rival(player).company();
    const int32_t group = c.rarest_group(kTooFew);
    if (group == kNoGroup || c.recipes_on_menu() >= menu_size(c)) return Outcome::Done;
    Recipe* const r = invent(c, c.number(), group, game().current_city());
    r->target_group() = group;
    c.recipes().add(r);
    c.pay(Expense::Planning, kPrice, false, kAll);
    return Outcome::GoOn;
}

// One recipe for each group, and any others until there are eight.
bool Rivals::choose_menu(int32_t player) {
    constexpr int32_t kGroups = 7, kLeast = 8;
    Company& c = *rival(player).company();
    const int32_t count = c.recipes().count;
    if (!count) return true;
    for (int32_t i = 0; i < count; ++i) c.put_on_menu(&*c.recipes().at<Recipe>(i), false);
    for (int32_t group = 0; group < kGroups; ++group) if (Recipe* const r = c.best_unused_for(group)) c.put_on_menu(r, true);
    int32_t missing = kLeast - c.recipes_on_menu();
    for (int32_t i = 0; i < count && missing > 0; ++i) {
        Recipe& r = *c.recipes().at<Recipe>(i);
        if (r.on_menu()) continue;
        c.put_on_menu(&r, true);
        --missing;
    }
    return true;
}
bool Rivals::review_menu(int32_t player) {
    constexpr int32_t kMostQuarters = 99;       // that a recipe remembers
    Rival& rival = this->rival(player);
    Company& c = *rival.company();
    c.forget_sales();
    int32_t quarter = game().quarter();
    for (int32_t i = 0; i < c.recipes_on_menu(); ++i) {
        Recipe& r = *c.recipe_on_menu(i);
        quarter = std::min(quarter, kMostQuarters);
        r.recently_sold() += truncate(r.profit(quarter - 1, nullptr, kAll));
    }
    if (rival.automatic() & Company::kInventsRecipes) {
        const WorkList slow(c.slow_sellers());
        for (int32_t i = 0; i < slow->count; ++i)
            if (Recipe& r = *slow->at<Recipe>(i); c.uses(&r)) c.put_on_menu(&r, false);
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
    constexpr int32_t kResults = 5;             // the view between two quarters
    if (game().view() == kResults) return;
    for (int32_t player = 0; player < kPlayers; ++player) {
        Rival& r = rival(player);
        if (!r.exists() || !r.is_computer()) continue;
        Company& c = *r.company();
        for (int32_t i = c.recipes().count; i-- > 0;)
            if (Recipe& recipe = *c.recipes().at<Recipe>(i); !c.uses(&recipe)) c.remove_recipe(&recipe);
    }
}

// Repairs everywhere, and solves one problem.
Outcome Rivals::check_restaurants(int32_t player) {
    constexpr int32_t kWorn = 34;
    const int32_t count = rival(player).company()->restaurants().count;
    fight_vermin(player);
    for (int32_t i = 0; i < count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (r && r->building() && !r->building()->count_visitors(Role::Thug)) { float price; r->repair_all(true, kWorn, &price); }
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
    Company& c = *rival(player).company();
    for (int32_t i = 0; i < c.restaurants().count; ++i) {
        Restaurant* const r = restaurant(player, i, true);
        if (!r || r->count_vermin() <= 0 || r->building()->count_visitors(Role::Exterminator) > 0) continue;
        const int32_t method = c.money() > kRich ? 2 : 1;
        if (count_on_the_way(game(), Job(method), Role::Exterminator, r->building().get(), kNobody) <= 0) game().city(r->city())->send_exterminator(method, *r);
    }
}

// Every hour of a restaurant; does something when a whole day has been reported.
void Rivals::work_hour(Restaurant& r) {
    constexpr float kStaffPrice = 750, kPricesPrice = 350;
    constexpr int kLeastHours = 3;
    Company& c = *game().company_or_none(r.company());
    SlotReport day[kSlots];
    r.copy_reports(day);
    if (!rival_of(c).is_computer()) {           // the user can buy the same service
        if (r.computer_plans() & Restaurant::kPlansStaff) { plan_shifts(r, day); c.pay(Expense::Planning, kStaffPrice, false, kAll); }
        if (r.computer_plans() & Restaurant::kPlansPrices) { set_prices(r); c.pay(Expense::Planning, kPricesPrice, false, kAll); }
        r.forget_reports();
        return;
    }
    if (24 - std::count(r.open_hours(), r.open_hours() + 24, 0) < kLeastHours) return;
    for (int i = 0; i < kSlots; ++i) if (!day[i].complete && r.open_hours()[i * 3]) return;
    plan_shifts(r, day);
    enlarge_if_crowded(r);
    choose_music(r, day);
    enlarge_if_worthwhile(r, day);
    r.forget_reports();
    if (r.remove_graffiti()) set_prices(r);
}

Outcome Rivals::advertise(int32_t player) {
    put_up_posters(player);
    Company& c = *rival(player).company();
    if (c.level() < 1) return Outcome::Done;
    for (int32_t i = 0, count = c.campaigns().count; i < count; ++i) improve_advertising(player, *c.campaigns().at<AdCampaign>(i));
    share_advertising_money(player);
    return Outcome::Done;
}
namespace {
// most money for a day
constexpr int32_t kCompanyAdvertising = Move::kMostForCompany, kRestaurantAdvertising = Move::kMostForRestaurant, kPoster = Move::kPosterMoney;
}
// Tries every slogan, means and competitor and keeps what has most effect.
bool Rivals::improve_advertising(int32_t player, AdCampaign& campaign) {
    constexpr int32_t kLeastLevel = 3, kLeastRestaurants = 3, kSlogans = 12, kMeans = 4;
    Company& c = *rival(player).company();
    const int32_t company = rival(player).company_number();
    if (campaign.kind() != AdCampaign::Kind::Poster) c.stop_advertising(&campaign, false);
    switch (campaign.kind()) {
    case AdCampaign::Kind::Company:
        if (c.level() < kLeastLevel || c.restaurants().count < kLeastRestaurants) return false;
        campaign.daily_cost() = kCompanyAdvertising;
        break;
    case AdCampaign::Kind::Restaurant: campaign.daily_cost() = kRestaurantAdvertising; break;
    case AdCampaign::Kind::Poster: campaign.daily_cost() = kPoster; break;
    }
    // The ingredient on which the menu depends most.
    if (c.recipes().count > 0) {
        Game& g = game();
        int32_t value[kIngredients]{};
        for (int32_t i = 0; i < c.recipes().count; ++i) {
            Recipe* const r = c.recipes().at<Recipe>(i);
            if (!r || !r->on_menu()) continue;
            for (int n = 0; n < kIngredients; ++n) if (r->amount(n) > 0) value[n] += truncate(g.ingredient(n)->price()) * r->amount(n);
        }
        const auto* const dearest = std::ranges::max_element(value);
        if (*dearest > 0) campaign.ingredient() = int32_t(dearest - value) + 1;
    }
    campaign.slogan() = 0;
    campaign.praises() = 0;
    campaign.against() = kNobody;
    const auto effect = [&] { return campaign.rating(company); };
    int32_t now = effect(), gain = 0, best = 0;
    // The comparison starts anew whenever the best gain so far is 0.
    const auto compare = [&](int32_t choice) { if (const int32_t g = effect() - now; !gain || g > gain) { gain = g; best = choice; } };
    for (int32_t slogan = 1; slogan <= kSlogans; ++slogan) { campaign.slogan() = slogan; compare(slogan); }
    campaign.slogan() = gain > 0 ? best : 0;
    if (gain > 0) now += gain;
    for (int32_t i = 0; i < kMeans; ++i) {
        const int32_t before = campaign.praises();
        campaign.praises() = before | 1 << i;
        if (const int32_t g = effect() - now; g > 0) now += g;
        else campaign.praises() = before;
    }
    gain = best = 0;
    for (int32_t i = 0, count = game().company_count(); i < count; ++i) {
        if (i == company) continue;
        campaign.against() = i;
        compare(i);
    }
    campaign.against() = gain > 0 ? best : kNobody;
    return true;
}
// Divides a part of the profit among company and restaurants, by effect.
void Rivals::share_advertising_money(int32_t player) {
    constexpr int kMost = 41;                   // one for the company, for each of 20 restaurants, and posters
    constexpr double kShareOfCash = 0.05;
    constexpr int32_t kLeastEffect = 41;
    struct Entry { AdCampaign* a; int32_t effect, value, most; bool settled; };
    Entry entries[kMost];
    Company& c = *rival(player).company();
    const int32_t company = rival(player).company_number();
    int32_t money = truncate(c.profit_of_last_year()) >> 5;
    money += truncate(c.money() * kShareOfCash);
    const int32_t count = c.campaigns().count;
    int32_t sum = 0;
    for (int32_t i = 0; i < count; ++i) {
        Entry& e = entries[i];
        AdCampaign& a = *c.campaigns().at<AdCampaign>(i);
        e = {&a, 0, 0, 0, true};
        if (a.kind() == AdCampaign::Kind::Poster) continue;
        const bool everywhere = a.kind() == AdCampaign::Kind::Company;
        e.most = a.daily_cost() = everywhere ? kCompanyAdvertising : kRestaurantAdvertising;
        e.effect = a.rating(company);
        if (e.effect < kLeastEffect) a.start(false, company);
        else { e.settled = false; e.value = e.effect * (everywhere ? c.restaurants().count : 1); }
        sum += e.value;
    }
    do {                                        // once even without money: then it stops
        Entry* best = nullptr;
        for (int32_t i = 0; i < count; ++i) if (!entries[i].settled && (!best || entries[i].value > best->value)) best = &entries[i];
        if (!best) return;
        best->settled = true;
        // Advertising for the company replaces that for restaurants with less effect. Their share is still counted out below.
        if (best->a->kind() == AdCampaign::Kind::Company)
            for (int32_t i = 0; i < count; ++i) if (!entries[i].settled && entries[i].effect <= best->effect) {
                entries[i].settled = true;
                sum -= entries[i].value;
            }
        if (sum < 1) return;
        const int32_t share = std::min(best->value * money / sum, best->most);
        best->a->daily_cost() = share;
        best->a->start(share > 0, company);
        money -= share;
        sum -= best->value;
    } while (money > 0);
}

namespace {
constexpr double kNearEnoughForFreeOnes = 0.9;
constexpr int32_t kMorePosterReach = 75;
} // namespace
void Rivals::put_up_posters(int32_t player) {
    constexpr double kNear = 0.8;
    City& city = game().played_city();
    Company& c = *rival(player).company();
    if (c.level() < 2) return;
    for (int32_t i = 0, count = c.restaurants().count; i < count; ++i) {
        Restaurant& r = *c.restaurants().at<Restaurant>(i);
        const double reach = r.building()->advertising_radius() + kMorePosterReach;
        for (int32_t n = 0, walls = r.count_rivals(); n < walls; ++n) {
            const NearbyWall& b = *r.rivals()->at<NearbyWall>(n);
            Building& wall = *city.buildings().at<Building>(b.building);
            if (wall.type() != BuildingType::Poster) continue;
            if (reach * kNear > b.distance && wall.company() >= 0) put_up_poster(player, wall, r.number());
            if (reach * kNearEnoughForFreeOnes > b.distance && wall.company() == kNobody) put_up_poster(player, wall, r.number());
        }
    }
}
std::vector<Building*> Rivals::poster_walls(Restaurant& r) {
    City& city = game().played_city();
    const double reach = (r.building()->advertising_radius() + kMorePosterReach) * kNearEnoughForFreeOnes;
    std::vector<std::pair<int32_t, Building*>> near;
    for (int32_t n = 0, walls = r.count_rivals(); n < walls; ++n) {
        const NearbyWall& b = *r.rivals()->at<NearbyWall>(n);
        if (Building& wall = *city.buildings().at<Building>(b.building); wall.type() == BuildingType::Poster && wall.company() == kNobody && reach > b.distance)
            near.emplace_back(b.distance, &wall);
    }
    std::ranges::stable_sort(near, {}, &std::pair<int32_t, Building*>::first);
    std::vector<Building*> out;
    for (const auto& [distance, wall] : near) out.push_back(wall);
    return out;
}
// On a free wall, or in the place of the user's poster.
bool Rivals::put_up_poster(int32_t player, Building& wall, int32_t restaurant) {
    constexpr int32_t kAnger = 20, kRadius = 75;
    constexpr float kTimes = 10;                // the daily costs of the old poster
    Game& g = game();
    Company& c = *rival(player).company();
    if (wall.company() != kNobody) {
        if (wall.company() == rival(player).company_number()) return true;
        if (wall.company() != g.own_player_company()) return false;
        Company& owner = *g.company_or_none(wall.company());
        AdCampaign& old = *owner.poster_on(&wall);
        if (!c.pay(Expense::Crime, float(old.daily_cost() * kTimes), true, kAll)) return false;
        change_anger(player, kAnger);
        owner.stop_advertising(&old, false);
    }
    City& city = *g.city(wall.city());
    AdCampaign* a = c.poster_on(&wall);
    if (!a) {
        a = static_cast<AdCampaign*>(host().allocate(AdCampaign::kBytes));
        a->create();
        a->set_kind(AdCampaign::Kind::Poster);
        a->place() = wall.place();
        a->restaurant() = restaurant;
    }
    improve_advertising(player, *a);
    Influence* const signs = wall.influence().get();
    a->daily_cost() = kPoster;
    a->start(true, rival(player).company_number());
    c.campaigns().add(a);                     // a second time when it was there already
    city.set_owner(wall, rival(player).company_number());
    city.show_poster(true, wall, c);
    signs->base() = kRadius;
    if (g.shown_building().get() == &wall) tell_window(game().main_window(), kPosterPutUp, 1);
    return true;
}
} // namespace pc2::sim
