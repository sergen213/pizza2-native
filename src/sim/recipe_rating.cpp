// How good a pizza is: its look, its taste, and how well its ingredients go together.
#include "sim/recipe.h"
#include "sim/game_queries.h"
#include <algorithm>
#include <cstdlib>
#include <iterator>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"

namespace pc2::sim {
namespace {
constexpr int32_t kViewWidth = 800, kLastX = 799, kLastY = 599;     // the picture of the pizza editor; the last column and row do not count
constexpr int32_t kCentreX = 266, kCentreY = 274;                   // of the pizza
constexpr uint8_t kNoPizza = 0, kEdge = 0xff;                       // in the mask of the pizza; other values: number of the sector, from 1

struct Pair { uint8_t a, b; };
constexpr Pair kMatching[] = {
    {0, 67}, {0, 80}, {1, 11}, {1, 74}, {1, 85}, {2, 15}, {2, 16}, {2, 74}, {3, 24}, {3, 27}, {4, 15}, {4, 28}, {4, 67}, {5, 8}, {5, 28}, {5, 76},
    {6, 43}, {7, 66}, {9, 15}, {9, 23}, {9, 24}, {10, 12}, {10, 14}, {10, 23}, {10, 25}, {10, 66}, {10, 76}, {11, 74}, {12, 66}, {12, 74}, {13, 36},
    {13, 37}, {13, 31}, {13, 75}, {13, 85}, {14, 18}, {14, 48}, {15, 28}, {15, 31}, {16, 25}, {16, 28}, {16, 31}, {17, 42}, {17, 81}, {18, 24},
    {18, 76}, {18, 85}, {19, 25}, {19, 45}, {19, 30}, {20, 25}, {20, 26}, {21, 32}, {21, 33}, {21, 81}, {22, 69}, {22, 85}, {23, 66}, {24, 54},
    {24, 62}, {25, 57}, {25, 58}, {25, 84}, {27, 48}, {27, 63}, {27, 81}, {28, 82}, {29, 85}, {32, 40}, {32, 41}, {32, 53}, {33, 40}, {33, 41},
    {33, 53}, {36, 40}, {36, 41}, {37, 40}, {37, 41}, {37, 53}, {39, 66}, {40, 53}, {41, 53}, {42, 55}, {42, 61}, {43, 46}, {43, 47}, {43, 52},
    {44, 60}, {44, 68}, {45, 51}, {45, 71}, {45, 85}, {30, 62}, {30, 63}, {31, 66}, {31, 75}, {31, 85}, {46, 47}, {46, 53}, {46, 77}, {47, 53},
    {47, 77}, {50, 61}, {51, 52}, {52, 81}, {54, 68}, {54, 70}, {54, 81}, {74, 75}, {75, 85}, {76, 75}, {76, 85}, {80, 85},
};
constexpr Pair kClashing[] = {
    {15, 46}, {15, 47}, {15, 48}, {15, 49}, {15, 50}, {15, 51}, {15, 52}, {15, 53}, {15, 54}, {15, 55}, {15, 56}, {15, 57}, {15, 58}, {15, 59},
    {15, 60}, {15, 62}, {15, 65}, {85, 47}, {85, 46}, {85, 48}, {85, 49}, {85, 50}, {85, 51}, {85, 52}, {85, 53}, {85, 54}, {85, 55}, {85, 56},
    {85, 57}, {85, 58}, {85, 59}, {85, 60}, {85, 61}, {85, 62}, {85, 63}, {85, 65}, {23, 40}, {23, 41}, {23, 42}, {23, 43}, {23, 44}, {23, 45},
    {27, 40}, {27, 41}, {27, 32}, {27, 33}, {27, 34}, {27, 35}, {27, 31}, {29, 40}, {29, 41}, {29, 42}, {29, 43}, {29, 44}, {29, 45}, {29, 30},
    {40, 61}, {41, 61}, {42, 70}, {42, 78}, {43, 69}, {43, 79}, {44, 80}, {44, 71}, {45, 74}, {45, 77}, {30, 68},
};

// Pieces that look different when they are turned. For the two bigger cuts the list names those that do not.
constexpr uint8_t kRoundWhole[] = {0, 17, 28, 30, 36, 39, 42, 43, 44, 45, 48, 49, 57, 58, 59, 65};
constexpr uint8_t kRoundHalved[] = {0, 8, 10, 13, 14, 15, 16, 22, 28, 36, 39, 43, 44, 45, 48, 51, 53, 54, 55, 59, 60, 62, 63};
constexpr uint8_t kDirectedSliced[] = {0, 1, 2, 3, 7, 9, 10, 13, 17, 18, 19, 20, 21, 24, 27, 32, 34, 35, 37, 38, 40, 45, 48, 49, 51, 54, 55, 56, 57, 58, 60, 61, 65};
constexpr uint8_t kDirectedChopped[] = {9, 17, 38, 53, 59, 62, 65};
bool has_direction(Topping& t) {
    const auto in = [&](const auto& list) { return std::ranges::contains(list, t.ingredient()); };
    switch (t.cut()) {
    case 0: return !in(kRoundWhole);
    case 1: return !in(kRoundHalved);
    case 2: return in(kDirectedSliced);
    default: return in(kDirectedChopped);
    }
}
uint8_t pizza_at(int32_t x, int32_t y) { return game().pizza_view().field<Ptr<uint8_t>>(0x18)[y * kViewWidth + x]; }

// The piece opposite to another one: from the piece through the centre and on, for as long as it was to the centre.
Topping* opposite(List& toppings, Topping& topping) {
    constexpr int32_t kNear = 15;
    int32_t x = topping.x(), y = topping.y();
    const int32_t dx = kCentreX - x, dy = kCentreY - y, step_x = x <= kCentreX ? 1 : -1, step_y = y <= kCentreY ? 1 : -1;
    const bool along_x = std::abs(dx) > std::abs(dy);
    const float slope = dx ? float(double(dy) / dx) : 0;
    bool passed_centre = false;
    int32_t steps = 0;
    while (pizza_at(x, y) != kNoPizza) {
        if (x == kCentreX && y == kCentreY) passed_centre = true;
        if (passed_centre && steps < kNear) {
            for (int32_t i = 0; i < toppings.count; ++i) {
                Topping* const t = toppings.at<Topping>(i);
                const int32_t across = t->x() - x, down = t->y() - y;
                if (t != &topping && across * across + down * down < kNear * kNear) return t;
            }
        }
        if (along_x) {
            x += step_x;
            y = rounded(float((double(x) - kCentreX) * slope + kCentreY));
        } else {
            y += step_y;
            if (slope != 0) x = rounded(float((double(y) - kCentreY) / slope + kCentreX));
        }
        steps += passed_centre ? -1 : 1;
    }
    return nullptr;
}
} // namespace

int32_t Recipe::rating_of(int32_t group) {
    int32_t value = 0;
    if (group == kAll) {
        for (int32_t g = 0; g < kGuestGroups; ++g) value += rating(g);
        value /= kGuestGroups;
    } else value = rating(group == guest_group::Celebrities ? guest_group::BigShots : group);
    return clamp_percent(value);
}
double Recipe::average_rating(const uint8_t* groups) {
    int32_t sum = 0, count = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) if (groups[g] == 1) { sum += rating_of(g); ++count; }
    return count ? double(sum) / count : 0;
}

void Recipe::rate(int32_t company) {
    for (int32_t s = 0; s < kSectors; ++s) coverage(s) = 0;
    for (int32_t i = 0; i < toppings().count; ++i) {
        Topping& t = *toppings().at<Topping>(i);
        locate(t);
        cover(t);
    }
    rate_originality();     // with the amounts of the last time: a change shows only when the recipe is rated again
    sum_up();
    rate_evenness();
    rate_symmetry();
    average_properties();
    rate_look();
    rate_taste();
    rate_harmony();
    rate_total(company);
}
void Recipe::locate(Topping& t) {
    Ingredient& i = *game().ingredient(t.ingredient());
    t.x() = (i.width(t.cut(), t.direction()) >> 1) + t.left();
    t.y() = (i.height(t.cut(), t.direction()) >> 1) + t.top();
}
// Adds the pixels under a piece to the sectors of the pizza. Every piece counts as a disc, whatever it looks like.
void Recipe::cover(Topping& t) {
    Ingredient& ingredient = *game().ingredient(t.ingredient());
    const int32_t size = std::min(ingredient.width(t.cut(), t.direction()), ingredient.height(t.cut(), t.direction()));
    if (size < 1) return;
    const float scale = float(size * (1 / 4096.0)), step = float(2048.0 / size);
    const int32_t x = t.x(), y = t.y();
    int32_t row = y < 0 ? -y : 0;
    if (y > kLastY) row = y - kLastY;
    const uint8_t* const mask = game().pizza_view().field<Ptr<uint8_t>>(0x18).get();
    const int32_t* const circle = map_ports().library().circle_widths();
    int32_t pixels[kSectors]{};
    const auto count_row = [&](int32_t at, int32_t half) {
        if (at < 0 || at >= kLastY) return;
        for (int32_t i = std::max(x - half, 0), end = std::min(x + half, kLastX); i < end; ++i) {
            const uint8_t sector = mask[at * kViewWidth + i];
            if (sector != kNoPizza && sector != kEdge) ++pixels[sector - 1];
        }
    };
    for (; row < size; ++row) { // the middle row counts twice
        if (y + row > kLastY && y - row < 0) break;
        const int32_t half = truncate(circle[truncate(row * double(step))] * double(scale));
        count_row(y + row, half);
        count_row(y - row, half);
    }
    for (int32_t s = 0; s < kSectors; ++s) coverage(s) += pixels[s];
}

// A recipe is a copy when another one, of any company, uses nearly the same ingredients in nearly the same amounts.
void Recipe::rate_originality() {
    constexpr int32_t kNoticeable = 10; // grams
    is_original() = 1;
    for (int32_t c = 0; c < kCompanies; ++c) {
        Company* const company = game().company_or_none(c);
        if (!company) continue;
        for (int32_t r = 0; r < company->recipes().count; ++r) {
            Recipe* const other = company->recipes().at<Recipe>(r);
            if (!other || other == this) continue;
            int32_t used = 0, alike = 0, only_here = 0, only_there = 0;
            for (int32_t i = 0; i < kIngredients; ++i) {
                const double mine = amount(i), its = other->amount(i);
                used += other->contains(i);
                if (contains(i) && other->contains(i)) alike += its >= mine * double(0.8f) && its <= mine * double(1.2f);
                else if (contains(i)) only_here += amount(i) > kNoticeable;
                else only_there += other->amount(i) > kNoticeable;
            }
            if (only_here < 2 && only_there < 2 && (used == alike || (used > 2 && alike >= truncate(used * 0.8)))) {
                is_original() = 0;
                return;
            }
        }
    }
}
// Evenly covered: every sector between half and twice the average.
void Recipe::rate_evenness() {
    int32_t sum = 0, bare = 0;
    for (int32_t s = 0; s < kSectors; ++s) { sum += coverage(s); bare += coverage(s) < 1; }
    const int32_t average = sum / kSectors, least = truncate(average * 0.5), most = average * 2;
    int32_t points = 100 - bare * 20;
    for (int32_t s = 0; s < kSectors; ++s) if (coverage(s) < least || coverage(s) > most) points -= 10;
    evenness() = std::max(points, 0);
}
void Recipe::rate_symmetry() {
    constexpr int32_t kMostPieces = 19; // of one ingredient in one cut; with more nobody looks at single pieces
    int32_t possible_pairs = 0;
    pairs() = directed_pairs() = alignment() = symmetry() = 0;
    for (int32_t i = 0; i < kIngredients; ++i) {
        if (!amount(i)) continue;
        for (int32_t cut = 0; cut < kCuts; ++cut) {
            const WorkList alike(new_list());
            for (int32_t n = 0; n < toppings().count; ++n) {
                Topping* const t = toppings().at<Topping>(n);
                if (t->ingredient() == i && t->cut() == cut) alike->add(t);
            }
            if (alike->count > kMostPieces) continue;
            possible_pairs += alike->count / 2;
            while (alike->count > 0) {
                Topping* const t = alike->at<Topping>(0);
                if (Topping* const other = opposite(*alike, *t)) {
                    ++pairs();
                    rate_pair(*t, *other);
                    alike->remove(alike->position_of(address_of(other)));
                }
                alike->remove(0);
            }
        }
    }
    for (int32_t n = 0; n < pairs(); ++n) symmetry() += std::min((n + 1) * 5, 20);
    symmetry() = clamp_percent(symmetry() + (pairs() - possible_pairs) * 10);
    alignment() = clamp_percent(rounded(directed_pairs() > 0 ? float(double(alignment()) / directed_pairs()) : 0) * 100);
}
// Opposite pieces look best when they point in opposite directions, 4 of 8 steps apart: 2 points. The same direction costs 2.
void Recipe::rate_pair(Topping& a, Topping& b) {
    if (!has_direction(a)) return;
    int32_t turn = a.direction() - b.direction();
    if (turn > kDirections / 2) turn -= kDirections;
    if (turn < -kDirections / 2) turn += kDirections;
    alignment() += std::abs(turn) - 2;
    ++directed_pairs();
}
void Recipe::average_properties() {
    int32_t total = 0;
    cut_look() = refinement() = thrill() = 0;
    for (int32_t i = 0; i < toppings().count; ++i) {
        Topping& t = *toppings().at<Topping>(i);
        Ingredient& ingredient = *game().ingredient(t.ingredient());
        const int32_t grams = ingredient.weight(t.cut());
        total += grams;
        cut_look() += ingredient.look(t.cut()) * grams;
        refinement() += ingredient.refinement() * grams;
        thrill() += ingredient.thrill() * grams;
    }
    for (int32_t* const sum : {&cut_look(), &refinement(), &thrill()}) *sum = rounded(total > 0 ? float(double(*sum) / total) : 0);
}
void Recipe::rate_look() {
    using namespace guest_group;
    const double even = evenness(), symmetric = symmetry(), cuts = cut_look(), aligned = alignment();
    look(Kids) = truncate(even * 0.33 + symmetric * 0.7);
    look(Teens) = truncate(even * 0.7 + symmetric * 0.33);
    look(Students) = truncate(cuts * 50 + symmetric * 0.5);
    look(Louts) = truncate((aligned + symmetric) * 0.2 + even * 0.6);
    look(Yuppies) = truncate(cuts * 60 + symmetric * 0.4);
    look(BigShots) = truncate(aligned * 0.3 + cuts * 30 + symmetric * 0.4);
    look(Gothics) = truncate(aligned * 0.4 + cuts * 30 + symmetric * 0.33);
    look(Tourists) = truncate((even + aligned) * 0.33 + symmetric * 0.4);
    for (int32_t g = 0; g < kGuestGroups; ++g) look(g) = clamp_percent(look(g));
}
void Recipe::rate_taste() {
    using namespace guest_group;
    constexpr int32_t kBig = 200, kVeryBig = 300, kFewPieces = 20; // grams
    for (int32_t g = 0; g < kGuestGroups; ++g) taste(g) = 0;
    taste(Students) += (thrill() + refinement()) * 5;
    taste(Louts) -= thrill() * 10;
    taste(Yuppies) += thrill() * 5 + refinement() * 10;
    taste(BigShots) += (thrill() + refinement()) * 10;
    taste(Gothics) += refinement() * 5 - thrill() * 10;
    taste(Tourists) += thrill() * 10;
    if (is_original()) { taste(Yuppies) += 30; taste(BigShots) += 5; taste(Gothics) += 30; taste(Tourists) += 30; }
    if (weight() > kBig) { taste(Kids) += 10; taste(Teens) += 40; taste(BigShots) -= 20; }
    if (weight() > kVeryBig) { taste(Louts) += 40; taste(Yuppies) -= 20; taste(Gothics) -= 20; taste(Tourists) += 40; }
    City& city = *game().city(game().current_city()); // the city on the screen, also for recipes of other cities
    for (int32_t g = 0; g < kGuestGroups; ++g) {
        for (int32_t k = 1; k < kIngredientKinds; ++k) taste(g) += share(k) * city.taste(k, g);
        if (toppings().count < kFewPieces) taste(g) -= (kFewPieces - toppings().count) * 5;
    }
}
void Recipe::rate_harmony() {
    using namespace guest_group;
    int32_t points[kIngredientKinds]{};
    const auto judge = [&](const auto& list, int32_t value) {
        for (const Pair& p : list) {
            if (!contains(p.a) || !contains(p.b)) continue;
            points[game().ingredient(p.a)->kind()] += value;
            points[game().ingredient(p.b)->kind()] += value;
        }
    };
    judge(kMatching, 1);
    judge(kClashing, -1);
    const int32_t hearty = points[kind::Meat] + points[kind::Fish], seasoned = points[kind::Cheese] + points[kind::Spice];
    const int32_t vegetable = points[kind::Vegetable], fruit = points[kind::Fruit];
    harmony(Kids) = hearty + seasoned * 3;
    harmony(Teens) = hearty + seasoned * 2;
    harmony(Students) = fruit + vegetable * 2 + seasoned;
    harmony(Louts) = hearty * 4;
    harmony(Yuppies) = (fruit + vegetable * 2) * 2;
    harmony(BigShots) = (vegetable + fruit * 2) * 2;
    harmony(Gothics) = hearty * 3;
    harmony(Tourists) = fruit + vegetable + seasoned + hearty;
    // Too much of a good thing: above 20 every further point counts against the pizza.
    for (int32_t g = 0; g < kGuestGroups; ++g) if (harmony(g) > 20) harmony(g) = 40 - harmony(g);
}
void Recipe::rate_total(int32_t company) {
    int32_t bonus = 0;
    if (company == game().own_player_company()) {
        Missions& m = *game().player(0)->missions();
        bonus = (m.better_recipes() * 2 - m.worse_recipes()) * 5;
    }
    for (int32_t g = 0; g < kGuestGroups; ++g) rating(g) = clamp_percent(((taste(g) + look(g)) / 2 + harmony(g)) * (bonus + 100) / 100);
}

// ---- with the price ---------------------------------------------------------------------------------------------------
// Each group expects a price, higher in rich cities and in bigger restaurants. More costs points; less brings some, up to a
// limit of the group.
void Recipe::compute_price_effect(Restaurant& restaurant, float price) {
    constexpr int32_t kMostBonus[kGuestGroups] = {40, 10, 20, 30, 5, 0, 40, 20};
    City& city = *game().city(restaurant.city());
    float expected[kGuestGroups];
    for (int32_t g = 0; g < kGuestGroups; ++g) { price_effect(g) = 0; expected[g] = float(accepted_price(city, g)); }
    const double comfort = restaurant.size() == 1 ? 2 : restaurant.size() == 2 ? 4 : 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) {
        if (comfort > 0) expected[g] = float(city.wealth() * comfort + expected[g]);
        if (price > expected[g]) price_effect(g) = truncate((double(price) / expected[g] - 1) * -50);
        else if (price < expected[g]) price_effect(g) = std::min(price == 0 ? 100 : truncate((double(expected[g]) / price - 1) * 50), kMostBonus[g]);
    }
}
int32_t Recipe::rating_at_price(Restaurant& restaurant, float price, int32_t group) {
    if (group == guest_group::Celebrities) group = guest_group::BigShots;
    if (!game().city(restaurant.city())) return 0;
    compute_price_effect(restaurant, price);
    if (group != kAll) return price_effect(group) + rating(group);
    int32_t sum = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) sum += price_effect(g) + rating(g);
    return sum / kGuestGroups;
}
int32_t Recipe::rating_in_city(Restaurant& restaurant, int32_t group, float price) {
    City& city = *game().city(restaurant.city());
    if (group == guest_group::Celebrities) group = guest_group::BigShots;
    const int32_t basis = rating_at_price(restaurant, price, group);
    int32_t used = 0, popularities = 0, favourites = 0;
    for (int32_t i = 0; i < kIngredients; ++i) {
        if (!contains(i)) continue;
        int32_t popularity, favourite;
        city.appeal(false, uint8_t(group), *game().ingredient(i), popularity, favourite);
        if (i != 0) { popularities += popularity; ++used; } // tomatoes belong to every pizza
        favourites += favourite;
    }
    return clamp_percent((used ? popularities / used + favourites : -40) + basis);
}
} // namespace pc2::sim
