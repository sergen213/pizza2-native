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
Outcome Rivals::furnish(int32_t player, Restaurant& r, FurnishingOrder order) {
    constexpr uint32_t kPieces = 40;
    Rival& rival = this->rival(player);
    order = ordered_by_mind(r, order);
    if (r.pending_change() != Restaurant::NoChange && r.pending_change() != Restaurant::Furnish) return Outcome::Done;
    Building& b = *r.building();
    if (b.hours_of_work()) return Outcome::TryAgain;
    if (b.visitors().count > 0) { r.request_change(Restaurant::Furnish); return Outcome::Done; }
    if (r.furniture().count > 0) {
        if (!(r.warnings() & Restaurant::EquipmentMissing) && r.furniture().count >= kWaitsForGuests) return Outcome::Done;
        r.clear_room(false);
        r.finish_furnishing();
    }
    const bool bare = order.style == Restaurant::kBare;
    if (order.style != -1) r.style() = bare ? 0 : order.style;
    else if (rival.cash() < kPoor) r.style() = 0;
    else favourite_style(r);
    const int32_t style = r.style(), company = r.company();

    Furnisher room(r, look_for(order), kPieces);
    if (!room.plan_room()) { room.drop_plan(); return Outcome::TryAgain; }

    const Furnisher::Costs costs = room.costs();
    const auto pay = [&](int32_t price) { return r.spend(int(Expense::Furniture), float(price), true, kAll); };
    bool furnished = true;
    if (bare) {
        room.put_in_place(false);
        r.style() = Restaurant::kBare;
    } else if (pay(costs.all) || (rival.is_computer() && !mind_decides(player))) room.put_in_place(true);  // computer players get it even without money
    else if (rival.is_computer()) {                 // somebody who decides for one does not
        r.spend(int(Expense::Furniture), float(costs.essential), false, kAll);
        room.put_in_place(false);
    } else if (pay(costs.essential)) room.put_in_place(false);
    else furnished = false;                         // the original forgets to free the plan here, and so in add_ovens()
    r.forget_reports();
    if (!furnished) { tell_no_money_for_furniture(r); return Outcome::NoMoney; }

    r.check_equipment();
    r.map()->mark_furniture(r);
    r.map()->build_footpaths();
    r.rate_room();
    if (rival.is_computer() || company != game().own_player_company()) {
        choose_music(r, nullptr);
        set_prices(r);
        return Outcome::Done;
    }
    Missions& missions = *game().player(0)->missions();
    r.spend(int(Expense::Planning), float(planning_price(style, order, missions)), false, kAll);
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
