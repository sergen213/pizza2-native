// Recipes the program makes up: for computer players and for the well-known pizzas every company starts with.
#include "sim/recipe.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include "sim/archives.h"
#include "sim/branch_views.h"
#include "sim/city.h"
#include "sim/new_list.h"
#include "sim/program.h"
#include "sim/rounding.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
struct Range { float low = 0, high = 0; };
enum class Main { Meat, Fish, Both, Count };                        // what the pizza is about
struct Plan {
    Range weight;                                                   // grams of the whole pizza
    Range meat_or_fish, meat_beside_fish, fish_beside_meat;         // percent of the weight
    Range cheese, spice, vegetable, fruit;
};
// What each group of guests likes, from kids to tourists.
constexpr Plan kPlans[kGuestGroups] = {
    {{201, 500}, {11, 30}, {6, 20}, {5, 10}, {31, 55}, {0, 5}, {8, 10}, {0, 10}},
    {{201, 500}, {11, 30}, {6, 20}, {5, 10}, {31, 35}, {0, 5}, {8, 10}, {16, 40}},
    {{150, 500}, {0, 10}, {0, 5}, {0, 5}, {11, 15}, {0, 5}, {31, 35}, {31, 45}},
    {{301, 500}, {31, 55}, {20, 30}, {11, 25}, {11, 30}, {0, 5}, {8, 10}, {0, 10}},
    {{150, 300}, {0, 15}, {0, 10}, {0, 5}, {0, 10}, {0, 5}, {31, 40}, {16, 40}},
    {{150, 200}, {0, 10}, {0, 5}, {0, 5}, {0, 10}, {0, 5}, {16, 35}, {31, 55}},
    {{150, 300}, {31, 60}, {20, 30}, {11, 30}, {0, 10}, {0, 5}, {10, 30}, {0, 10}},
    {{150, 500}, {0, 35}, {0, 20}, {0, 15}, {0, 30}, {0, 5}, {10, 35}, {0, 35}},
};
constexpr Plan kMargherita = {{150, 200}, {}, {}, {}, {40, 55}, {0, 10}, {25, 40}, {}};
constexpr Plan kSalamiOrHam = {{150, 200}, {30, 40}, {}, {}, {20, 30}, {0, 10}, {20, 30}, {}};
// The ingredients of the famous pizzas.
constexpr int32_t kTomatoes = 0, kSalami = 22, kHam = 24, kGouda = 73, kOregano = 80;

constexpr int32_t kOuterRing = 5, kMiddleRing = 8, kInnerRing = 10, kCentreRing = 13;   // rings are counted from the edge, from 1
constexpr int32_t kPlaces = 32;                                                         // start positions on a ring, from 1

int32_t draw(const Range& r) { return int32_t(random().in_range(truncate(r.low), uint32_t(truncate(r.high)))); }
int32_t draw_place() { return int32_t(random().in_range(1, kPlaces)); }

// The ingredients of a kind, the most liked first. The last one keeps its place.
List* favourites(City& city, int32_t group, uint8_t kind) {
    struct Candidate { Ingredient* ingredient; int32_t liked; } candidates[kIngredients + 1];
    const WorkList all(game().ingredients_of(kind));
    List* const result = new_list();
    const int32_t count = all->count;
    for (int32_t i = 0; i < count; ++i) {
        Ingredient* const ingredient = all->at<Ingredient>(i);
        int32_t popularity, favourite;
        candidates[i] = {ingredient, city.appeal(true, uint8_t(group), *ingredient, popularity, favourite)};
    }
    for (int32_t end = count - 2; end > 0; --end)
        for (int32_t i = 0; i < end; ++i) if (candidates[i].liked < candidates[i + 1].liked) std::swap(candidates[i], candidates[i + 1]);
    for (int32_t i = 0; i < count; ++i) result->add(candidates[i].ingredient);
    return result;
}
// How many of the liked ingredients come into question: the less precise the recipe, the more.
int32_t choice(int32_t count, int32_t precision) {
    const double wanted = std::max(count * double(0.01f) * (100 - precision), 3.0);
    return truncate(std::min(wanted, double(count)));
}
int32_t famous_ingredient(int32_t famous, uint8_t kind) {
    switch (kind) {
    case kind::Vegetable: return kTomatoes;
    case kind::Cheese: return kGouda;
    case kind::Spice: return kOregano;
    default: return famous == Recipe::Salami ? kSalami : kHam; // only these two have meat, and none has fish or fruit
    }
}
// These groups see how a piece is cut.
bool looks_closely(int32_t group) { return group == guest_group::Students || (group >= guest_group::Yuppies && group <= guest_group::Gothics); }
} // namespace

void Recipe::invent(int32_t company, int32_t group, int32_t precision, int32_t city_id, int32_t famous) {
    toppings().create(0);
    vtable() = host().vtable(Class::Recipe);
    sales() = nullptr;
    on_menu() = is_changed() = 0;
    target_group() = group;
    constexpr int32_t kMargheritaName = 2356, kSalamiName = 2357, kHamName = 2358, kPizza = 2359;    // phrases
    switch (famous) {
    case Margherita: std::strcpy(name(), texts()[kMargheritaName]); break;
    case Salami: std::strcpy(name(), texts()[kSalamiName]); break;
    case Ham: std::strcpy(name(), texts()[kHamName]); break;
    default: std::snprintf(name(), kMostNameBytes, "%s %s", texts()[kPizza], phrases::kGuestGroups[group]); break;
    }
    make_name_unique(company, name(), name());
    start_empty();
    City& city = *game().city(city_id);
    const int32_t percent = precision == 0 ? 20 : precision == 1 ? 50 : 100;
    placement_file() = address_of(program().files->open("Ingredients.tab"));

    Range parts[kIngredientKinds]{};
    Plan plan = famous == Margherita ? kMargherita : kSalamiOrHam;
    Main main = Main::Meat;
    if (famous == Unknown) {
        const uint32_t dice = random().in_range(1, 10);
        main = dice >= 5 ? Main::Meat : dice >= 3 ? Main::Fish : Main::Both;
        plan = kPlans[group];
    }
    const int32_t grams = draw(plan.weight);
    if (main == Main::Both) { parts[kind::Meat] = plan.meat_beside_fish; parts[kind::Fish] = plan.fish_beside_meat; }
    else parts[main == Main::Meat ? kind::Meat : kind::Fish] = plan.meat_or_fish;
    parts[kind::Cheese] = plan.cheese;
    parts[kind::Spice] = plan.spice;
    parts[kind::Vegetable] = plan.vegetable;
    parts[kind::Fruit] = plan.fruit;

    // The less precise, the further the real weight can lie from the plan.
    const int32_t slack = (100 - percent) * 2;
    const float target = float(double(random().in_range(0, uint32_t(slack / 2))) + grams - slack);
    for (int32_t k = 0; k < kIngredientKinds; ++k) {
        planned(k) = 0;
        parts[k].low = float(parts[k].low * double(0.01f) * target);
        parts[k].high = float(parts[k].high * double(0.01f) * target);
    }
    constexpr int32_t kMostTurns = 1000;
    for (int32_t k = 1, turn = 0; turn < kMostTurns; ++turn) {
        const double more = double(draw(parts[k])) + planned(k);
        planned(k) = more > parts[k].high ? parts[k].high : float(more);
        double sum = 0;
        for (int32_t n = kIngredientKinds; --n > 0;) sum += planned(n);
        if (truncate(sum) >= truncate(target)) break;
        if (++k == kIngredientKinds) k = 1;
    }

    // Tomatoes first, spread over all rings.
    Ingredient& tomatoes = *game().ingredient(kTomatoes);
    float& left = planned(tomatoes.kind());
    int32_t cut = tomatoes.best_cut(), pieces = truncate(left) / tomatoes.weight(cut);
    constexpr int32_t kEnoughForAllRings = 24;
    if (pieces < kEnoughForAllRings) {
        const int32_t all = truncate(left);
        cut = kCuts - 1;
        pieces = all / tomatoes.weight(cut);
    }
    constexpr struct { int32_t ring, count; } kRings[] = {{kOuterRing, 16}, {kMiddleRing, 8}, {kInnerRing, 4}};
    for (const auto& r : kRings) {
        if (pieces < r.count) continue;
        left = float(double(left) - place(r.ring, tomatoes, draw_place(), cut, r.count));
        pieces -= r.count;
    }
    if (pieces > 0) left = float(double(left) - place(kCentreRing, tomatoes, 1, cut, 1));

    constexpr struct { uint8_t kind; uint32_t most; } kOrder[] = {{kind::Meat, 3}, {kind::Fish, 3}, {kind::Fruit, 3}, {kind::Vegetable, 2}, {kind::Cheese, 2},
        {kind::Spice, 2}};
    for (const auto& o : kOrder) if (planned(o.kind) > 0) place_kind(city, group, percent, o.most, o.kind, famous);
    rate(company);
    program().files->close(*from_address<OpenFile>(placement_file()));
    sum_up();
    cost() = float(ingredient_cost());
}

// Chooses up to most_ingredients of one kind and lays them on the pizza. The cheapest gets the biggest part.
void Recipe::place_kind(City& city, int32_t group, int32_t precision, uint32_t most_ingredients, uint8_t kind, int32_t famous) {
    constexpr float kLeastGrams = 10;
    float& left = planned(kind);
    const WorkList liked(favourites(city, group, kind));
    const int32_t choices = choice(liked->count, precision);
    int32_t count = 1;
    if (famous == Unknown) {
        count = int32_t(random().in_range(1, most_ingredients));
        while (count > 1 && double(left) / count < kLeastGrams) --count;
        count = std::min(count, choices);
    }
    Ingredient* chosen[3]{};
    float parts[3]{}, prices = 0;
    for (int32_t i = 0; i < count; ++i) {
        chosen[i] = famous == Unknown ? liked->at<Ingredient>(int32_t(random().in_range(0, uint32_t(choices - 1))))
            : game().ingredient(famous_ingredient(famous, kind)).get();
        prices = float(chosen[i]->price() + prices);
        parts[i] = float(chosen[i]->price());
    }
    for (int32_t i = 0; i < count; ++i) parts[i] = float(parts[i] * 100.0 / prices);
    for (int32_t end = count - 1; end > 0; --end) {
        for (int32_t i = 0; i < end; ++i) {
            if (parts[i] < parts[i + 1]) std::swap(parts[i], parts[i + 1]);
            if (chosen[i + 1]->price() < chosen[i]->price()) std::swap(chosen[i], chosen[i + 1]);
        }
    }

    const auto lay = [&](int32_t ring, Ingredient& i, int32_t start, int32_t cut, int32_t pieces) {
        left = float(double(left) - place(ring, i, start, cut, pieces));
    };
    for (int32_t i = 0; i < count; ++i) {
        Ingredient& ingredient = *chosen[i];
        float grams = float(left * double(0.01f) * parts[i]);
        int32_t cut = looks_closely(group) ? ingredient.best_cut() : ingredient.any_cut();
        while (cut < kCuts) {
            const int32_t weight = ingredient.weight(cut), pieces = truncate(double(grams) / weight);
            if (pieces == 0) { ++cut; continue; }           // too heavy: cut it smaller
            if (pieces >= 4) {
                grams = float(double(grams) - weight * 4.0);
                const int32_t start = draw_place(), ring = int32_t(random().in_range(4, kInnerRing));
                lay(ring, ingredient, start, cut, 4);
                continue;
            }
            if (pieces != 2) lay(kCentreRing, ingredient, 1, cut, 1);
            if (pieces >= 2) {
                constexpr int32_t kOutermostRing = 12;
                const int32_t start = draw_place(), ring = int32_t(random().in_range(kOuterRing, kOutermostRing));
                lay(ring, ingredient, start, cut, 2);
            }
            break;
        }
    }
}

// Lays count equal pieces around a ring; those on opposite sides point in opposite directions.
float Recipe::place(int32_t ring, Ingredient& ingredient, int32_t start, int32_t cut, int32_t count) {
    const uint8_t number = uint8_t(ingredient.number() - 1);
    const int32_t weight = ingredient.weight(cut), places = game().ring_half(ring) * 2, distance = places / count;
    uint8_t directions[16]{};
    if (count == 1) directions[0] = uint8_t(random().in_range(0, kDirections - 1));
    for (int32_t i = 0; i < count / 2; ++i) {
        directions[i] = uint8_t(random().in_range(0, kDirections - 1));
        directions[count / 2 + i] = uint8_t((directions[i] + kDirections / 2) % kDirections);
    }
    for (int32_t i = 0; i < count; ++i) {
        Topping* const t = static_cast<Topping*>(host().allocate(Topping::kSize));
        t->create();
        t->ingredient() = number;
        t->direction() = directions[i];
        t->kind() = ingredient.kind();
        t->cut() = uint8_t(cut);
        toppings().add(t);
        start += distance;
        if (start > places) start -= places;
        int16_t x, y;
        // The table has a position for every ingredient, cut, direction, ring and place.
        const int32_t row = ((number * kCuts + cut) * kDirections + directions[i]) * kCentreRing + ring - 1;
        OpenFile& placements = *from_address<OpenFile>(placement_file());
        placements.seek((row * kPlaces + start - 1) * 4, OpenFile::From::Begin);
        for (int16_t* const v : {&x, &y}) program().files->read(reinterpret_cast<uint8_t*>(v), sizeof *v, placements);
        t->left() = x;
        t->top() = y;
        locate(*t);
        cover(*t);
    }
    return float(double(weight) * count);
}
} // namespace pc2::sim
