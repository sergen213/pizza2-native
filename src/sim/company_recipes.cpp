#include <algorithm>
#include <array>
#include <cstring>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/company_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/original_sort.h"
#include "sim/restaurant.h"

namespace pc2::sim {
int32_t Company::recipes_on_menu() {
    int32_t n = 0;
    for (Recipe* r : items<Recipe>(recipes())) n += r->on_menu() == 1;
    return n;
}
Recipe* Company::recipe_on_menu(int32_t position) {
    for (Recipe* r : items<Recipe>(recipes())) if (r->on_menu() == 1 && position-- == 0) return r;
    return nullptr;
}
int32_t Company::position_of_recipe(Recipe* r) { return recipes().position_of(address_of(r)); }
int32_t Company::menu_position_of(Recipe* wanted) {
    int32_t n = 0;
    for (Recipe* r : items<Recipe>(recipes())) {
        if (r == wanted) return n;
        n += r->on_menu() == 1;
    }
    return -1;
}
void Company::remove_recipe(Recipe* r) {
    company_ports().forget_recipe(r);
    if (const int32_t position = position_of_recipe(r); position >= 0) {
        recipes().remove(position);
        company_ports().destroy(r);
    }
    menu_changed();
}
void Company::put_on_menu(Recipe* r, bool on) {
    if (!r) return;
    r->on_menu() = on;
    menu_changed();
    company_ports().notify(Window::Info, Notice::MenuChanged);
}
bool Company::uses(Recipe* r) { return r->on_menu() || is_special(r); }
bool Company::is_special(Recipe* recipe) {
    for (Restaurant* r : items<Restaurant>(restaurants())) if (r->special_recipe().get() == recipe) return true;
    return false;
}

double Company::sales_share(Recipe* wanted, int32_t group) {
    CompanyPorts& ports = company_ports();
    const int32_t quarter = game().quarter();
    float all = 0;
    for (Recipe* r : items<Recipe>(recipes())) if (r->on_menu() == 1) all = float(ports.earned(r, quarter, group) + all);
    return all != 0 ? ports.earned(wanted, quarter, group) / all * 100 : 0;
}
Recipe* Company::most_sold_to(const uint8_t* groups, Restaurant* with_special) {
    CompanyPorts& ports = company_ports();
    Recipe* best = nullptr;
    int32_t most = 0;
    for (Recipe* r : items<Recipe>(recipes()))
        if (r->on_menu() == 1) if (const int32_t sold = ports.most_sold_in_a_quarter(r, groups); sold > most) { most = sold; best = r; }
    if (with_special) if (Recipe* const r = with_special->special_recipe().get(); r && ports.most_sold_in_a_quarter(r, groups) > most) return r;
    return best;
}
Recipe* Company::best_earner_with(const uint8_t* groups, Restaurant* with_special) {
    CompanyPorts& ports = company_ports();
    Recipe* best = nullptr;
    float most = 0;
    for (Recipe* r : items<Recipe>(recipes()))
        if (r->on_menu() == 1) if (const double earned = ports.most_earned_in_a_quarter(r, groups); earned > most) { most = float(earned); best = r; }
    if (with_special) if (Recipe* const r = with_special->special_recipe().get(); r && ports.most_earned_in_a_quarter(r, groups) > most) return r;
    return best;
}

int32_t Company::rarest_group(int32_t limit) {
    std::array<int32_t, Recipe::kGuestGroups> counts{};
    for (Recipe* r : items<Recipe>(recipes())) ++counts[size_t(r->made_for())];
    int32_t rarest = -1;
    for (int32_t group = 0; group < Recipe::kGuestGroups; ++group)
        if (counts[size_t(group)] < limit) { limit = counts[size_t(group)]; rarest = group; }
    return rarest;
}
Recipe* Company::best_unused_for(int32_t group) {
    Recipe* best = nullptr;
    int32_t most = 0;
    for (Recipe* r : items<Recipe>(recipes()))
        if (!r->on_menu()) if (const int32_t rating = company_ports().rating(r, group); rating > most) { most = rating; best = r; }
    return best;
}
int32_t Company::average_rating(int32_t group) {
    if (!recipes().count) return 0;
    int32_t sum = 0;
    for (Recipe* r : items<Recipe>(recipes())) sum += company_ports().rating(r, group);
    return sum / recipes().count;
}
void Company::forget_sales() { for (Recipe* r : items<Recipe>(recipes())) r->recently_sold() = 0; }

// Recipes that sell less than half the average, the slowest first.
List* Company::slow_sellers() {
    constexpr uint32_t kSpare = 10;
    struct Entry { int32_t position, sold; };
    const int32_t count = recipes().count;
    auto* const entries = static_cast<Entry*>(host().allocate((uint32_t(count) + kSpare) * sizeof(Entry)));
    auto* const slow = static_cast<List*>(host().allocate(sizeof(List)));
    slow->create(0);
    if (count > 0) {
        int32_t sum = 0;
        for (int32_t i = 0; i < count; ++i) {
            entries[i] = {i, recipes().at<Recipe>(i)->recently_sold()};
            sum += entries[i].sold;
        }
        if (const int32_t average = sum / count; average > 0) {
            std::stable_sort(entries, entries + count, [](const Entry& a, const Entry& b) { return a.sold < b.sold; });
            for (int32_t i = 0; i < count; ++i) if (entries[i].sold < average / 2) slow->add(recipes().at<Recipe>(entries[i].position));
        }
    }
    host().release(entries);
    return slow;
}

// The two ingredients that are in most recipes.
void Company::favourite_ingredients(int32_t& first, int32_t& second) {
    struct Entry { int32_t ingredient, recipes; };
    std::array<Entry, Recipe::kIngredients> uses;
    for (int32_t i = 0; i < Recipe::kIngredients; ++i) uses[size_t(i)] = {i, 0};
    for (Recipe* r : items<Recipe>(recipes()))
        for (int32_t i = 1; i < Recipe::kIngredients; ++i) uses[size_t(i)].recipes += r->pieces()[i] > 0;
    original_sort(std::span<Entry>(uses), [](const Entry& a, const Entry& b) { return b.recipes - a.recipes; });
    first = uses[0].ingredient;
    second = uses[1].ingredient;
}
int32_t Company::favourite_flavour() {
    std::array<int32_t, 7> points{-1}, order{0, 1, 2, 3, 4, 5, 6};                      // 0 is no flavour
    for (Recipe* r : items<Recipe>(recipes())) for (size_t i = 1; i < points.size(); ++i) points[i] += r->flavours()[i - 1];
    original_sort(std::span<int32_t>(order), [&](int32_t a, int32_t b) {
        const int32_t x = points[size_t(a)], y = points[size_t(b)];
        return x == y ? 0 : x < y ? 1 : -1;
    });
    return order[0];
}
int32_t Company::most_sold(int32_t quarter) {
    int32_t most = 0;
    for (Recipe* r : items<Recipe>(recipes())) most = std::max(most, company_ports().sold(r, quarter));
    return most;
}
int32_t Company::all_sold(int32_t quarter) {
    int32_t sum = 0;
    for (Recipe* r : items<Recipe>(recipes())) sum += company_ports().sold(r, quarter);
    return sum;
}

// The player starts with an empty recipe with the name of the contest, everybody else with a finished one.
void Company::prepare_contest_recipe() {
    CompanyPorts& ports = company_ports();
    City& city = game().city();
    if (contest_recipe()) ports.destroy(contest_recipe().get());
    const auto allocate = [] { return static_cast<Recipe*>(host().allocate(Recipe::kBytes)); };
    if (number() == game().own_player_company()) {
        Recipe* const r = allocate();
        ports.create_recipe(r);
        std::strcpy(r->name(), ports.contest_name(city.contest_group()));
        contest_recipe() = r;
    } else {
        const int32_t group = city.contest_group();
        random().in_range(0, 2);                                        // drawn and not used
        Recipe* const r = allocate();
        ports.invent_recipe(r, number(), group, city.number(), kAny);
        contest_recipe() = r;
    }
}
} // namespace pc2::sim
