// The statistics about recipes: how much the ones on the menu are sold, earn and please.
#include <algorithm>
#include <cstdio>
#include "sim/game_queries.h"
#include "sim/new_list.h"
#include "sim/original_sort.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/stream.h"
#include "sim/text_numbers.h"
#include "sim/view_pages_town.h"
#include "sim/view_town_internal.h"

namespace pc2::sim {
namespace {
enum { kFirstLine = 1002, kScrollBar = 1010, kRestaurantName = 1014, kFirstOrder = 1016, kFirstGroup = 1019, kFirstName = 1037, kCanvas = 1053, kEnd, kMost,
    kHelp = 8000, kFirstShown };
constexpr int32_t Sold = 0, Profit = 1, Rating = 2, Orders = 3; // by which they are listed
constexpr int32_t kRows = 8, kValues[kRows] = {1045, 1046, 1048, 1047, 1052, 1051, 1050, 1049};
constexpr int32_t kGroups = 9, kGroupOfButton[kGroups] = {0, 3, 6, 1, 4, 7, 2, 5, 8};
constexpr int32_t kEverywhere = kAll, kAllRestaurants = 274; // phrase

auto& state() { return town_view_state().recipes; }
Restaurant* shown_branch(Company& own) { return state().restaurant == kEverywhere ? nullptr : own.restaurants().at<Restaurant>(state().restaurant); }
Recipe& recipe(int32_t position) { return *state().all->at<Recipe>(state().sorted[position]); }
bool is_shown(int32_t position) { return state().shown[state().sorted[position]] != 0; }
double value_of(Recipe& r, int32_t quarter) {
    const auto& s = state();
    return s.order == Sold ? r.sold(quarter, s.groups, s.restaurant) : r.profit(quarter, s.groups, s.restaurant);
}
Colour colour_of(Company& own, Restaurant* branch, Recipe& r) {
    constexpr int32_t kOwnPizza = 20;                       // of one restaurant
    return line_colour(branch && branch->own_pizza() == &r ? kOwnPizza : own.menu_position_of(&r));
}
void sort_recipes(Game& g) {
    auto& s = state();
    const int32_t count = s.all->live;
    for (int32_t i = 0; i < count; ++i) s.sorted[i] = i;
    if (count <= 0 || !g.clock().days) return;
    const int32_t last = g.clock().days - 1;
    original_sort(std::span(s.sorted.get(), size_t(count)), [&](int32_t a, int32_t b) { // the best one first
        Recipe &first = *s.all->at<Recipe>(a), &second = *s.all->at<Recipe>(b);
        const float x = float(s.order == Rating ? first.average_rating(s.groups) : value_of(first, last));
        const double y = s.order == Rating ? second.average_rating(s.groups) : value_of(second, last);
        return x == y ? 0 : y < x ? -1 : 1;
    });
}
void forget_recipes() {
    auto& s = state();
    if (s.sorted) host().release(s.sorted.get());
    s.sorted = nullptr;
    if (s.all) delete_list(s.all.get());
    s.all = nullptr;
}
void list_recipes(Game& g, gui::Window& w) {
    auto& s = state();
    Company& own = own_company(g);
    forget_recipes();
    s.all = new_list();
    const int32_t on_menu = own.recipes_on_menu();
    for (int32_t i = 0; i < on_menu; ++i) s.all->add(own.recipe_on_menu(i));
    if (Restaurant* const r = shown_branch(own); r && r->own_pizza()) s.all->add(r->own_pizza().get());
    const int32_t count = s.all->live;
    if (count > 0) s.sorted = static_cast<int32_t*>(host().allocate(uint32_t(count) * 4));
    sort_recipes(g);
    for (int32_t row = 0; row < std::min(count, kRows); ++row) w.press(kFirstShown + row, s.shown[s.sorted[row]] == 1);
}
void show_recipes(Game& g, gui::Window& w, int32_t first) {
    auto& s = state();
    Company& own = own_company(g);
    Restaurant* const branch = shown_branch(own);
    const int32_t count = s.all->live, played = g.clock().days;
    if (count <= kRows) first = 0;
    for (int32_t row = 0; row < std::min(count, kRows); ++row) {
        Recipe& r = recipe(first + row);
        w.press(kFirstShown + row, is_shown(first + row));
        w.set_text(kFirstName + row, r.name());
        w.set_text_colour(kFirstName + row, colour_of(own, branch, r));
        if (!played) {
            show_phrase(w, kValues[row], kBlank);
            continue;
        }
        w.set_text_colour(kValues[row], kPlain);
        if (s.order == Sold) show_number(w, kValues[row], r.sold(played - 1, s.groups, s.restaurant));
        else if (s.order == Profit) print(w, kValues[row], "%s$", Hundredths(r.profit(played - 1, s.groups, s.restaurant)).text);
        else w.set_text(kValues[row], Hundredths(r.average_rating(s.groups)).text);
    }
}
void draw_graph(Game& g, gui::Window& w) {
    constexpr int32_t kEdge = 5;
    auto& s = state();
    gui::Canvas& curves = canvas(w, kCanvas);
    curves.clear();
    const int32_t played = g.clock().days;
    if (!played) return show_no_data(curves, *s.font);
    if (!s.all || !s.all->live) return curves.redraw();
    Company& own = own_company(g);
    Restaurant* const branch = shown_branch(own);
    const Quarters quarters(played);
    const int32_t count = s.all->live, width = curves.size().width - kEdge, height = curves.size().height - kEdge;
    gui::Brush* const unused = curves.round_brush(0, kEdge);     // as in the original
    float most = 0;
    if (s.order == Sold) {
        if (Recipe* const best = own.most_sold_to(s.groups, branch)) most = float(best->most_sold_on_a_day(s.groups));
    } else if (s.order == Profit) {
        if (Recipe* const best = own.best_earner_with(s.groups, branch)) most = float(best->best_daily_profit(s.groups));
    } else most = 100;
    const float step = float(double(width) / (s.order == Rating ? count : quarters.count()));
    w.set_text(kMost, most > 0 ? Hundredths(most).text : texts()[kBlank]);
    print(w, kEnd, "%d/%d", g.clock().shown_quarter + 1, g.clock().year);
    const float scale = most > 0 ? float(double(height) / most) : 0;
    if (s.order == Rating) {                                // one column for each
        float left = 0;
        for (int32_t i = 0; i < count; ++i) if (is_shown(i)) {
            Recipe& r = recipe(i);
            const float right = float(double(left) + step), size = float(r.average_rating(s.groups) * scale);
            const Colour colour = colour_of(own, branch, r);
            curves.fill(truncate(left), height - truncate(size), truncate(right), height, colour);
            left = right;
        }
    } else for (int32_t i = 0; i < count; ++i) if (is_shown(i)) {
        Recipe& r = recipe(i);
        const float begin = quarters.first ? float(height - value_of(r, quarters.first - 1) * scale) : float(height);
        draw_curve(curves, height, step, 2, begin, quarters.first, quarters.end, colour_of(own, branch, r), [&](int32_t quarter) {
            return value_of(r, quarter) * scale;
        });
    }
    curves.redraw();
    gui::Canvas::delete_brush(unused);
}
void show_again(Game& g, gui::Window& w) {
    list_recipes(g, w);
    show_recipes(g, w, state().first);
    draw_graph(g, w);
}
} // namespace

void fill_recipe_statistics(gui::Window& w, bool opens) {
    Game& g = game();
    auto& s = state();
    town_view_ports().at_end(w, TownViewPorts::Page::Recipes);
    load_graph_font(s.font);
    if (opens) one_down(w, {kFirstOrder + Sold, kFirstOrder + Profit, kFirstOrder + Rating});
    w.press(kFirstOrder + s.order, true);
    for (int32_t i = 0; i < kGroups; ++i) w.press(kFirstGroup + i, s.groups[kGroupOfButton[i]]);
    int32_t count = own_company(g).recipes_on_menu();
    if (Restaurant* const r = g.shown_restaurant().get(); r && s.restaurant != kEverywhere) {
        s.restaurant = r->number();
        w.set_button_text(kRestaurantName, r->name());
        if (r->own_pizza()) ++count;
    } else {
        s.restaurant = kEverywhere;
        w.set_button_text(kRestaurantName, texts()[kAllRestaurants]);
    }
    for (const int32_t id : {kEnd, kMost}) show_phrase(w, id, kBlank);
    w.show(kScrollBar, count != 0);
    s.first = 0;
    for (int32_t row = 0; row < kRows; ++row) show_all(w, {kFirstName + row, kFirstLine + row, kValues[row], kFirstShown + row}, count != 0);
    if (s.all) delete_list(s.all.get());
    s.all = nullptr;
    if (count > 0) {
        list_recipes(g, w);
        if (count > kRows) set_scroll_bar(w, kScrollBar, count - kRows, s.first);
        else {
            w.hide_now(kScrollBar);
            for (int32_t row = kRows - 1; row >= count; --row) hide_all(w, {kFirstLine + row, kFirstName + row, kValues[row], kFirstShown + row});
        }
        show_recipes(g, w, s.first);
    }
    draw_graph(g, w);
}
void end_recipe_statistics() {
    forget_recipes();
    release(state().font);
}
void on_recipe_statistics_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    const List& branches = own_company(g).restaurants();
    if ((note == gui::Note::Button || note == gui::Note::Slider || note == gui::Note::SliderChanged) && g.dialog()) close_dialog(g);
    switch (note) {
    case gui::Note::Button:
        if (id == kHelp) help(g, "sk_rezepte.txt", text_id::kRecipes);
        else if (id >= kFirstGroup && id < kFirstGroup + kGroups) {
            s.groups[kGroupOfButton[id - kFirstGroup]] = value != 0;
            show_again(g, w);
        } else if (id >= kFirstOrder && id < kFirstOrder + Orders) {
            s.order = id - kFirstOrder;
            show_again(g, w);
        } else if (id >= kFirstShown && id < kFirstShown + kRows) {
            if (!s.all || s.first + id - kFirstShown >= s.all->live) break;     // the list became shorter after the click; the original writes anywhere
            s.shown[s.sorted[s.first + id - kFirstShown]] = int32_t(value);
            draw_graph(g, w);
        } else if (id == kRestaurantName) {
            List* const lines = new_list();
            lines->add(new_entry(texts()[kAllRestaurants], uint32_t(kEverywhere)));
            for (int32_t i = 0; i < branches.live; ++i)
                lines->add(new_entry(branches.at<Restaurant>(i)->name(), uint32_t(branches.at<Restaurant>(i)->number())));
            choose_from_list(g, kRecipesOfChosen, texts()[text_id::kRecipes], texts()[text_id::kChooseRestaurant], lines, 0, nullptr);
        }
        break;
    case gui::Note::Slider: if (id == kScrollBar) s.first = int32_t(value) / kSliderStep; break;
    case gui::Note::SliderChanged: if (id == kScrollBar) show_recipes(g, w, int32_t(value) / kSliderStep); break;
    case gui::Note::Answer:
        if (id == kOtherRestaurant) {
            int32_t chosen = int32_t(value);
            if (chosen != kEverywhere) if (Restaurant* const r = branches.at<Restaurant>(chosen)) chosen = r->number();
            if (chosen == s.restaurant) break;
            s.restaurant = chosen;
            fill_recipe_statistics(w, false);
        } else if (id == kRecipesOfChosen) {
            const int32_t chosen = g.dialog_value();
            if (chosen != kEverywhere) if (Restaurant* const r = branches.at<Restaurant>(chosen)) show_restaurant(g, *r);
            if (chosen == s.restaurant) break;
            s.restaurant = chosen;
            fill_recipe_statistics(w, false);
            if (s.restaurant != kEverywhere) tell_main_window(g, kOtherRestaurant, uint32_t(branches.at<Restaurant>(s.restaurant)->number()));
        } else if (id == kDayHasPassed) fill_recipe_statistics(w, false);
        break;
    default: break;
    }
}
void save_recipe_statistics(Writer& out) {
    out.put(state().restaurant);
    out.put(state().order);
    out.write(state().groups, kGroups);
}
void load_recipe_statistics(Reader& in) {
    in.get(state().restaurant);
    in.get(state().order);
    in.read(state().groups, kGroups);
}
} // namespace pc2::sim
