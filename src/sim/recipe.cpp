// A recipe: its toppings, sales and place on the menus.
#include "sim/recipe.h"
#include <algorithm>
#include <cstdio>
#include <cstring>
#include "sim/branch_views.h"
#include "sim/new_list.h"
#include "sim/restaurant.h"
#include "sim/rounding.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
constexpr int32_t kLastVersionWithSpareByte = 42;

Topping* new_topping() {
    auto* const t = static_cast<Topping*>(host().allocate(Topping::kSize));
    t->vtable() = host().vtable(Class::Topping);
    return t;
}
template <class Topping, class Visit> void visit_saved(Topping& t, Visit visit) {
    visit(t.ingredient()); visit(t.kind()); visit(t.cut()); visit(t.left()); visit(t.top()); visit(t.direction()); visit(t.removed());
    visit(t.x()); visit(t.y());
}
bool selected(const uint8_t* groups, int32_t group) { return !groups || (group >= 0 && group < kGuestGroups && groups[group] == 1); }

// The sales of one day, or of all, in one restaurant, or in all.
template <class Add> void for_sales(List* sales, int32_t day, int32_t restaurant, Add add) {
    if (!sales) return;
    for (int32_t i = 0; i < sales->count; ++i) {
        const Sale& s = *sales->at<Sale>(i);
        if ((day == kAll || s.day == day) && (restaurant == kAll || s.restaurant == restaurant)) add(s);
    }
}
} // namespace

void Topping::create() {
    vtable() = host().vtable(Class::Topping);
    left() = top() = x() = y() = -1;
    ingredient() = kind() = cut() = direction() = 0xff;
    removed() = 0;
}
void Topping::save(Writer& w) { visit_saved(*this, [&](auto& v) { w.put(v); }); }
void Topping::load(Reader& r) { visit_saved(*this, [&](auto& v) { r.get(v); }); }

// ---- sales -------------------------------------------------------------------------------------------------------
void Recipe::add_sale(const Sale& sale) {
    if (!sales()) sales() = new_list();
    auto* const s = static_cast<Sale*>(host().allocate(sizeof(Sale)));
    *s = sale;
    sales()->add(s);
}
// The original adds in float, so the order and the rounding of every step count.
double Recipe::revenue(int32_t day, int32_t restaurant) {
    float sum = 0;
    for_sales(sales().get(), day, restaurant, [&](const Sale& s) { sum = float(double(sum) + s.revenue); });
    return sum;
}
double Recipe::profit(int32_t day, const uint8_t* groups, int32_t restaurant) {
    float sum = 0;
    for_sales(sales().get(), day, restaurant, [&](const Sale& s) { if (selected(groups, s.group)) sum = float(double(sum) + s.profit); });
    return sum;
}
int32_t Recipe::sold(int32_t day, const uint8_t* groups, int32_t restaurant) {
    int32_t sum = 0;
    for_sales(sales().get(), day, restaurant, [&](const Sale& s) { if (selected(groups, s.group)) sum += s.count; });
    return sum;
}
int32_t Recipe::first_day() {
    if (!sales()) return 0;
    constexpr int32_t kLaterThanAny = 99'999'999;
    int32_t day = kLaterThanAny;
    for_sales(sales().get(), kAll, kAll, [&](const Sale& s) { day = std::min(day, s.day); });
    return day;
}
int32_t Recipe::last_day() {
    if (!sales()) return 0;
    int32_t day = -1;
    for_sales(sales().get(), kAll, kAll, [&](const Sale& s) { day = std::max(day, s.day); });
    return day;
}
double Recipe::best_daily_revenue(int32_t restaurant) {
    float best = 0;
    if (sales()) for (int32_t day = first_day(), last = last_day(); day <= last; ++day) best = std::max(best, float(revenue(day, restaurant)));
    return best;
}
double Recipe::best_daily_profit(const uint8_t* groups) {
    float best = 0;
    if (sales()) for (int32_t day = first_day(), last = last_day(); day <= last; ++day) best = std::max(best, float(profit(day, groups, kAll)));
    return best;
}
int32_t Recipe::most_sold_on_a_day(const uint8_t* groups) {
    int32_t best = 0;
    if (sales()) for (int32_t day = first_day(), last = last_day(); day <= last; ++day) best = std::max(best, sold(day, groups, kAll));
    return best;
}

// ---- content -------------------------------------------------------------------------------------------------------
int32_t Recipe::visible_toppings() {
    int32_t n = 0;
    for (int32_t i = 0; i < toppings().count; ++i) n += !toppings().at<Topping>(i)->removed();
    return n;
}
int32_t Recipe::used_ingredients() {
    int32_t n = 0;
    for (int32_t i = 0; i < kIngredients; ++i) n += contains(i);
    return n;
}
double Recipe::ingredient_cost() {
    double sum = 0;
    for (int32_t i = 0; i < kIngredients; ++i) if (contains(i)) sum += game().ingredient(i)->price() * double(0.001f) * amount(i);
    return sum;
}
void Recipe::sum_up() {
    for (int32_t k = 0; k < kIngredientKinds; ++k) share(k) = 0;
    for (int32_t i = 0; i < kIngredients; ++i) amount(i) = 0;
    int32_t total = 0;
    for (int32_t i = 0; i < toppings().count; ++i) {
        Topping& t = *toppings().at<Topping>(i);
        if (t.removed()) continue;
        const int32_t grams = game().ingredient(t.ingredient())->weight(t.cut());
        amount(t.ingredient()) += grams;
        share(t.kind()) += grams;
        total += grams;
    }
    if (total > 0) for (int32_t k = 0; k < kIngredientKinds; ++k) share(k) = share(k) * 100 / total;
    weight() = total;
}
void Recipe::clear_ratings() {
    is_original() = 1;
    evenness() = symmetry() = cut_look() = thrill() = refinement() = alignment() = pairs() = directed_pairs() = 0;
    for (int32_t g = 0; g < kGuestGroups; ++g) look(g) = taste(g) = harmony(g) = rating(g) = 0;
}
double Recipe::menu_price(Restaurant& restaurant, int32_t margin_percent) {
    const int32_t fixed = restaurant.margin_fixed();
    if (margin_percent == kOwnMargin) margin_percent = restaurant.margin_percent();
    const float factor = float(restaurant.ingredient_factor() * (margin_percent * double(0.01f)));
    return double(cost()) * factor + fixed;
}
Recipe::PriceParts Recipe::price_parts(Restaurant& restaurant, int32_t margin_percent) {
    return {margin_percent == kOwnMargin ? restaurant.margin_percent() : margin_percent, restaurant.margin_fixed(),
            truncate(restaurant.ingredient_factor() * 100), cost()};
}

// ---- life ------------------------------------------------------------------------------------------------------------
void Recipe::start_empty() {
    for (int32_t i = 0; i < kIngredients; ++i) amount(i) = 0;
    for (int32_t s = 0; s < kSectors; ++s) coverage(s) = 0;
    for (int32_t k = 0; k < kIngredientKinds; ++k) share(k) = 0;
    clear_ratings();
}
void Recipe::create(bool with_toppings) {
    toppings().create(0);
    vtable() = host().vtable(Class::Recipe);
    sales() = nullptr;
    on_menu() = is_changed() = 0;
    target_group() = guest_group::BigShots;
    recently_sold() = 0;
    std::strcpy(name(), texts()[text_id::kNamelessPizza]);
    start_empty();
    constexpr int32_t kMiddle = 35;                     // of the picture of an ingredient
    const uint32_t count = random().in_range(7, 7);     // also drawn for an empty recipe
    for (uint32_t i = 0; with_toppings && i < count; ++i) {
        Topping* const t = new_topping();
        t->create();
        const uint32_t ingredient = random().in_range(0, kIngredients - 1);
        t->ingredient() = uint8_t(ingredient);
        t->kind() = game().ingredient(int32_t(ingredient))->kind();
        t->cut() = uint8_t(random().in_range(0, kCuts - 1));
        t->left() = int32_t(random().in_range(45, 400)) - kMiddle;
        t->top() = int32_t(random().in_range(53, 400)) - kMiddle;
        toppings().add(t);
    }
    sum_up();
    cost() = float(ingredient_cost());
}
void Recipe::name_after_main_ingredient(int32_t company) {
    // Tomatoes, ingredient 0, are on nearly every pizza and never name one. Without anything else the original takes the
    // number of the company as an ingredient.
    int32_t most = 0, main = company;
    for (int32_t i = 1; i < kIngredients; ++i) if (amount(i) > most) { most = amount(i); main = i; }
    char wish[80];
    std::snprintf(wish, sizeof wish, "%s", game().ingredient(main)->recipe_name());
    make_name_unique(company, name(), wish);
}
void Recipe::clear_toppings() {
    for (int32_t i = 0, n = toppings().count; i < n; ++i) host().release(toppings().at<Topping>(i));
    toppings().clear();
}
void Recipe::clear_sales() {
    if (!sales()) return;
    for (int32_t i = sales()->count; --i >= 0;) if (Sale* const s = sales()->at<Sale>(i)) host().release(s);
    sales()->clear();
}
void Recipe::destroy() {
    vtable() = host().vtable(Class::Recipe);
    clear_toppings();
    clear_sales();
    toppings().destroy();
}

void Recipe::save(Writer& w, bool with_sales) {
    w.write(name(), kMostNameBytes);
    w.put(cost());
    w.put(toppings().count);
    for (int32_t i = 0; i < toppings().count; ++i) toppings().at<Topping>(i)->save(w);
    w.write(&amount(0), kIngredients * 4);
    w.write(&share(0), kIngredientKinds * 4);
    w.put(weight());
    w.put(on_menu());
    w.write(&coverage(0), kSectors * 4);
    for (int32_t* const v : {&is_original(), &evenness(), &symmetry(), &cut_look(), &thrill(), &refinement(), &alignment()}) w.put(*v);
    for (int32_t* const ratings : {&look(0), &taste(0), &harmony(0), &rating(0)}) w.write(ratings, kGuestGroups * 4);
    const bool has_sales = sales() && with_sales;
    w.put(int32_t(has_sales));
    if (has_sales) {
        w.put(sales()->count);
        for (int32_t i = 0; i < sales()->count; ++i) w.put(*sales()->at<Sale>(i));
    }
    w.put(target_group());
    w.put(recently_sold());
}
void Recipe::load(Reader& r, int32_t version) {
    r.read(name(), kMostNameBytes);
    r.get(cost());
    const auto count = r.get<int32_t>();
    if (count < 0 || count > kMostSavedEntries) return r.fail();
    for (int32_t i = 0; i < count; ++i) {
        Topping* const t = new_topping();
        t->load(r);
        toppings().add(t);
    }
    r.read(&amount(0), kIngredients * 4);
    r.read(&share(0), kIngredientKinds * 4);
    r.get(weight());
    r.get(on_menu());
    if (version <= kLastVersionWithSpareByte) r.get<uint8_t>();
    r.read(&coverage(0), kSectors * 4);
    for (int32_t* const v : {&is_original(), &evenness(), &symmetry(), &cut_look(), &thrill(), &refinement(), &alignment()}) r.get(*v);
    for (int32_t* const ratings : {&look(0), &taste(0), &harmony(0), &rating(0)}) r.read(ratings, kGuestGroups * 4);
    sales() = nullptr;
    if (r.get<int32_t>()) {
        sales() = new_list();
        for (int32_t i = 0, n = r.get<int32_t>(); i < n; ++i) {
            auto* const s = static_cast<Sale*>(host().allocate(sizeof(Sale)));
            r.get(*s);
            sales()->add(s);
        }
    }
    r.get(target_group());
    r.get(recently_sold());
}
} // namespace pc2::sim
