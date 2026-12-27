// What the guests of a town like, and how fashion changes it.
#include <algorithm>
#include <utility>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/game_queries.h"
#include "sim/host.h"
#include "sim/ingredient.h"

namespace pc2::sim {
namespace {
constexpr int kKinds = kIngredientKinds - 1;        // without dough
constexpr int32_t kInFashion = 1, kOutOfFashion = -1, kMostInFashion = 2;
// Makes one entry fashionable. When there are two already, the first of them goes out.
void set_fashion(int32_t* entry[kKinds], int32_t& chosen) {
    int32_t** const end = entry + kKinds;
    const auto fashionable = [](const int32_t* e) { return *e == kInFashion; };
    if (std::count_if(entry, end, fashionable) >= kMostInFashion) **std::find_if(entry, end, fashionable) = 0;
    chosen = kInFashion;
}
} // namespace

// The kinds of ingredients begin with 1 and are used here without subtracting it. So every kind follows the trend that the
// city's file has for the next one, and spices follow the taste of kids for pop songs, which lies behind the trends.
int32_t& City::trend_of(int32_t kind) { return trends_and_music()[kind]; }

int32_t City::trend_appeal(uint8_t ingredient) {
    Ingredient* const i = game().ingredient(ingredient).get();
    if (!i || i->kind() < 1 || i->kind() > kKinds) return 0;
    const int32_t trend = trend_of(i->kind());
    return trend == kOutOfFashion ? -40 : trend ? 40 : 0;
}
int32_t City::appeal(bool completely, uint8_t group, Ingredient& i, int32_t& trend, int32_t& favourite) {
    const uint8_t number = uint8_t(i.number() - 1);
    trend = trend_appeal(number);
    favourite = 10 * int32_t(std::ranges::count(favourites()[group], int32_t(number)));
    int32_t sum = trend + favourite;
    if (!completely) return sum;
    switch (Role(group)) { // how thrilling it is
    case Role::Student: case Role::Yuppie: sum += i.thrill() * 5; break;
    case Role::BigShot: case Role::Tourist: sum += i.thrill() * 10; break;
    case Role::Lout: case Role::Gothic: sum -= i.thrill() * 10; break;
    default: break;
    }
    switch (Role(group)) { // how refined
    case Role::Student: case Role::Gothic: sum += i.refinement() * 5; break;
    case Role::Yuppie: case Role::BigShot: sum += i.refinement() * 10; break;
    default: break;
    }
    constexpr int32_t kPercentOfPrice[kGuestGroups] = {500, 500, 500, 500, 300, 200, 300, 500}; // what a kilogram may cost
    constexpr int32_t kTooDear = 1000;
    if (accepted_price(*this, group) / (kPercentOfPrice[group] * 0.01) < i.price()) sum -= kTooDear;
    return sum;
}
int32_t City::kind_appeal(int32_t group, int32_t kind) {
    // The table has a row of groups for every kind, but this looks for a row of kinds for every group. For the last groups it
    // reads what follows the table.
    const int32_t taste = taste_table()[group * kGuestGroups + kind];
    return taste == 0 ? 0 : taste == 1 ? 10 : -10;
}
int32_t City::style_taste(int32_t group, int32_t style) {
    if (style >= 0 && style < kStyles) return file().style_taste(Style(style))[group];
    return (file().noble_taste[group] + file().rustic_taste[group] + file().modern_taste[group] + file().simple_taste[group]) >> 2;
}

void City::adopt_favourites(int32_t company) {
    int32_t first, second;
    game().company_or_none(company)->favourite_ingredients(first, second);
    for (auto& group : favourites()) {
        group[0] = group[2];
        group[1] = first;
        group[2] = second;
    }
}
void City::raise_favourite(int32_t group, int32_t ingredient) {
    auto& list = favourites()[group];
    bool found = false;
    for (int i = 0; i < kFavourites; ++i) {
        if (list[i] != ingredient) continue;
        found = true;
        if (i == 0) return;
        std::swap(list[i], list[i - 1]);
    }
    if (!found) list[kFavourites - 1] = ingredient;
}

void City::new_trend(int32_t company) {
    const int32_t kind = company == kNobody ? int32_t(random().in_range(0, kKinds - 1)) : game().company_or_none(company)->favourite_kind();
    int32_t* trends[kKinds];
    for (int i = 0; i < kKinds; ++i) trends[i] = &file().trend[i];
    set_fashion(trends, trend_of(kind));
}
void City::new_kind_taste(int32_t group) {
    const uint32_t kind = random().in_range(0, kKinds - 1);
    int32_t* tastes[kKinds];
    for (int i = 0; i < kKinds; ++i) tastes[i] = &file().kind_taste[i][group];
    set_fashion(tastes, *tastes[kind]);
}
int32_t City::swap_style_taste(int32_t group, int32_t not_this, int32_t taste) {
    int32_t style;
    do style = int32_t(random().in_range(0, kStyles - 1)); while (style == not_this);
    return std::exchange(file().style_taste(Style(style))[group], taste);
}
void City::change_fashion() {
    // One group of guests likes another kind of furniture best. The search for its favourite is wrong in two ways: it compares
    // the third and fourth taste with the number of the style, not with the taste found so far. And when a group likes nothing
    // at all it takes a number that has nothing to do with taste, the address of the city.
    const int32_t group = int32_t(random().in_range(0, kGuestGroups - 1));
    Style favourite = Style::Simple;
    int32_t taste = file().simple_taste[group] > 0 ? file().simple_taste[group] : int32_t(address_of(this));
    if (file().rustic_taste[group] > 0) { favourite = Style::Rustic; taste = file().rustic_taste[group]; }
    if (file().modern_taste[group] > int32_t(favourite)) { favourite = Style::Modern; taste = file().modern_taste[group]; }
    if (file().noble_taste[group] > int32_t(favourite)) { favourite = Style::Noble; taste = file().noble_taste[group]; }
    file().style_taste(favourite)[group] = swap_style_taste(group, int32_t(favourite), taste);
}
} // namespace pc2::sim
