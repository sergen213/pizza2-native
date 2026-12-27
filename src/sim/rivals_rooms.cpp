// How computer players furnish restaurants.
#include "sim/building.h"
#include "sim/company.h"
#include "sim/furnishing.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/missions.h"
#include "sim/rival_mind_state.h"
#include "sim/rival_news.h"
#include "sim/rivals.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
constexpr int32_t kMedium = 2;                      // the grade when nothing was ordered: really the best one
constexpr int32_t kPoor = 80'000, kWaitsForGuests = 7;

// What the user pays for the service.
int32_t planning_price(int32_t style, const FurnishingOrder& order, Missions& missions) {
    int32_t price = (order.oven_grade + style * 4 + 5) * 250;
    if (order.grade == 0) price = price * 8 / 10;
    else if (order.grade == 2) price = price * 10 / 8;
    if (missions.free_furnishing()) return 0;
    return missions.dear_furnishing() ? half_as_much_again(price) : price;
}
Furnisher::Look look_for(const FurnishingOrder& order) {
    Furnisher::Look look;
    look.grade = order.grade == -1 ? kMedium : order.grade;
    look.oven_grade = order.oven_grade == -1 ? look.grade : order.oven_grade;
    look.only_essentials = order.style == Restaurant::kBare;
    if (order.colour == -1) { look.furniture_colour = random().next() & 1; look.wall_colour = random().next() & 1; }
    else look.furniture_colour = look.wall_colour = order.colour;
    return look;
}
} // namespace

// Anew, from the walls to the plants. Without enough money only with what is needed.
Outcome Rivals::furnish(int32_t player, Restaurant& restaurant, FurnishingOrder order) {
    constexpr uint32_t kPieces = 40;
    Rival& rival = this->rival(player);
    order = ordered_by_mind(restaurant, order);
    if (restaurant.pending_change() != Restaurant::NoChange && restaurant.pending_change() != Restaurant::Furnish) return Outcome::Done;
    Building& b = *restaurant.building();
    if (b.hours_of_work()) return Outcome::TryAgain;
    if (b.visitors().count > 0) { restaurant.request_change(Restaurant::Furnish); return Outcome::Done; }
    if (restaurant.furniture().count > 0) {
        if (!(restaurant.warnings() & Restaurant::EquipmentMissing) && restaurant.furniture().count >= kWaitsForGuests) return Outcome::Done;
        restaurant.clear_room(false);
        restaurant.finish_furnishing();
    }
    const bool bare = order.style == Restaurant::kBare;
    if (order.style != -1) restaurant.style() = bare ? 0 : order.style;
    else if (rival.cash() < kPoor) restaurant.style() = 0;
    else favourite_style(restaurant);
    const int32_t style = restaurant.style(), company = restaurant.company();

    Furnisher room(restaurant, look_for(order), kPieces);
    if (!room.plan_room()) { room.drop_plan(); return Outcome::TryAgain; }

    const Furnisher::Costs costs = room.costs();
    const auto pay = [&](int32_t price) { return restaurant.spend(int(Expense::Furniture), float(price), true, kAll); };
    bool furnished = true;
    if (bare) {
        room.put_in_place(false);
        restaurant.style() = Restaurant::kBare;
    } else if (pay(costs.all) || (rival.is_computer() && !mind_decides(player))) room.put_in_place(true);  // computer players get it even without money
    else if (rival.is_computer()) {                 // somebody who decides for one does not
        restaurant.spend(int(Expense::Furniture), float(costs.essential), false, kAll);
        room.put_in_place(false);
    } else if (pay(costs.essential)) room.put_in_place(false);
    else furnished = false;                         // the original forgets to free the plan here, and so in add_ovens()
    restaurant.forget_reports();
    if (!furnished) { tell_no_money_for_furniture(restaurant); return Outcome::NoMoney; }

    restaurant.check_equipment();
    restaurant.map()->mark_furniture(restaurant);
    restaurant.map()->build_footpaths();
    restaurant.rate_room();
    if (rival.is_computer() || company != game().own_player_company()) {
        choose_music(restaurant, nullptr);
        set_prices(restaurant);
        return Outcome::Done;
    }
    Missions& missions = *game().player(0)->missions();
    restaurant.spend(int(Expense::Planning), float(planning_price(style, order, missions)), false, kAll);
    if (missions.free_furnishing()) --missions.free_furnishing();
    else if (missions.dear_furnishing()) --missions.dear_furnishing();
    return Outcome::Done;
}
// About: another plan of the same room may cost something else.
int32_t Rivals::room_price(Restaurant& r, FurnishingOrder order) {
    const int32_t style = r.style();
    if (order.style != -1) r.style() = order.style;
    Furnisher room(r, look_for(order), 0);
    const int32_t price = room.plan_room() ? room.costs().all : 0;
    room.drop_plan();
    r.style() = style;
    return price;
}
// Into a room that is in use.
bool Rivals::add_ovens(Restaurant& r, int32_t count) {
    Furnisher room(r, {.furniture_colour = r.wallpaper(), .wall_colour = r.wallpaper()}, 0);
    room.add_ovens(count);
    const int32_t price = room.costs().all;
    if (!price) { room.drop_plan(); return false; }
    if (!r.spend(int(Expense::Furniture), float(price), true, kAll)) return false;
    room.put_in_place(true);
    return true;
}
} // namespace pc2::sim
