// Page of a restaurant of the user: what its pizzas cost, and how they sell.
#include <algorithm>
#include <array>
#include <cstdio>
#include "sim/branch_views.h"
#include "sim/recipe_pages.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_tools.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
enum { kScrollBar = 1064, kMargin = 1068, kMood = 1256, kMarginText = 1265, kSpecial = 1271, kOrders = 1272, kLastOrder = 1275, kLines = 1282,
    kFirstName = 1298 /* the next ones above it */,
       kSpecialPrice = 1309, kHelp = 8000, kLessFixed = 8002, kFixed, kMoreFixed };
constexpr int32_t kRows = 6, kPrices[kRows] = {1303, 1304, 1305, 1306, 1299, 1300};
constexpr int32_t kMostMargin = 500, kMostFixed = 99;
enum Order : int32_t { kByPrice, kByRevenue, kByShare, kByBestRevenue };

auto& state() { return branch_views().menu; }
double value_of(Recipe& recipe, Restaurant& r) {
    switch (state().sorted_by) {
    case kByPrice: return recipe.menu_price(r, Recipe::kOwnMargin);
    case kByRevenue: return recipe.revenue(game().clock().days, r.number());
    case kByShare: return own_company(game()).sales_share(&recipe, r.number());
    default: return recipe.best_daily_revenue(r.number());
    }
}
void sort_menu(Restaurant& r) {
    auto& s = state();
    Company& company = own_company(game());
    sort_recipes(s.order, s.count, [&](int32_t position) { return value_of(*company.recipe_on_menu(position), r); });
}
void show_menu_moods(gui::Window& w, Restaurant& r) {
    show_moods(w, kMood, texts()[text_id::kMenuRating], [&](int32_t group) { return r.menu_rating(group); });
}
void show_line(gui::Window& w, Restaurant& r, Recipe& recipe, int32_t name, int32_t price, int32_t button) {
    print(w, name, "%s", recipe.name());
    const double value = value_of(recipe, r);
    char hint[512] = "";
    if (state().sorted_by == kByPrice) {
        const auto parts = recipe.price_parts(r, r.margin_percent());
        std::snprintf(hint, sizeof hint, "%.2f$ %s\n  x %03d%% %s\n  x %03d%% %s\n---------\n+ %d$ %s", halves_up(parts.cost),
            texts()[text_id::kIngredientCosts], parts.level_percent, texts()[text_id::kSupplierPart],
                      parts.margin_percent, texts()[text_id::kExtra], parts.margin_fixed, texts()[text_id::kBasicPrice]);
    }
    w.set_hint(button, hint);
    print(w, price, "%0.2f", halves_up(value));
}
void show_lines(gui::Window& w, int32_t first) {
    auto& s = state();
    Restaurant& r = *game().shown_restaurant();
    if (Recipe* const special = r.own_pizza().get()) show_line(w, r, *special, kSpecial, kSpecialPrice, kSpecial);
    const int32_t rows = std::min(s.count, kRows);
    if (s.count <= kRows) first = 0;
    for (int32_t row = 0; row < rows; ++row)
        if (Recipe* const recipe = own_company(game()).recipe_on_menu(s.order.positions[row + first]))
            show_line(w, r, *recipe, kFirstName - row, kPrices[row], kLines + row);
}
void show_special(gui::Window& w, Restaurant& r) {
    Recipe* const special = r.own_pizza().get();
    w.set_button_text(kSpecial, special ? special->name() : texts()[text_id::kNoSpecialRecipes]);
    if (special) print(w, kSpecialPrice, "%0.2f", halves_up(special->menu_price(r, Recipe::kOwnMargin)));
    else w.set_text(kSpecialPrice, texts()[text_id::kSpace]);
}
void show_row(gui::Window& w, int32_t row, bool shown) {
    for (const int32_t id : {kLines + row, kFirstName - row, kPrices[row]}) {
        if (shown) w.show(id, true);
        else w.hide_now(id);
    }
}
void choose_special(Game& g, Restaurant& r) {
    Company& company = *state().company;
    const int32_t count = company.recipes().count;
    if (!count) {
        show_message(g, kHelpWasRead, texts()[text_id::kMenu], texts()[text_id::kNoRecipesAtAll], nullptr);
        return;
    }
    state().choices = new_choices();
    List& choices = *state().choices;
    if (r.own_pizza()) add_choice(choices, texts()[text_id::kDeleteSpecialRecipe]);
    for (int32_t i = 0; i < count; ++i) if (auto& recipe = *company.recipes().at<Recipe>(i); !recipe.on_menu())
        add_choice(choices, recipe.name(), uint32_t(i + 1));
    if (choices.count) choose_from_list(g, kRecipeForMenuChosen, texts()[text_id::kMenu], texts()[text_id::kChooseRecipeOfMenu], &choices, 0, nullptr);
    else show_message(g, kHelpWasRead, texts()[text_id::kMenu], texts()[text_id::kAllRecipesOnMenu], nullptr);    // the empty list stays in memory
}
void take_special(gui::Window& w, Game& g, Restaurant& r) {
    if (r.own_pizza()) r.remove_own_pizza();
    else if (!g.dialog_value()) return;
    if (const int32_t chosen = g.dialog_value()) r.set_own_pizza(state().company->recipes().at<Recipe>(chosen - 1));
    show_special(w, r);
}
void prices_changed(gui::Window& w, Restaurant& r, bool lines_too) {
    r.menu_rated() = 0;
    if (lines_too) show_lines(w, state().order.first);
    show_menu_moods(w, r);
}
} // namespace

void fill_branch_menu(gui::Window& w, bool is_new) {
    Game& g = game();
    auto& s = state();
    if (is_new) w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 4>{kOrders, kOrders + 1, kOrders + 2, kOrders + 3});
    w.press(kOrders + s.sorted_by, true);
    branch_ports().at_end(w, PageEnd::BranchMenu);
    Restaurant& r = *g.shown_restaurant();
    s.company = &own_company(g);
    s.order.first = 0;
    s.count = s.company->recipes_on_menu();
    s.order.marked = -1;
    sort_menu(r);
    if (Recipe* const shown = g.shown_recipe().get(); shown && shown->on_menu() == 1) s.order.marked = s.company->menu_position_of(shown);
    for (int32_t row = 0; row < kRows; ++row) show_row(w, row, true);
    w.show(kScrollBar, true);
    w.set_range(kMargin, 0, kMostMargin, false);
    w.set_value(kMargin, r.margin_percent());
    w.follow_slider(kMargin, true);
    print(w, kMarginText, "+ %d %%", r.margin_percent());
    print(w, kFixed, "%d $", r.margin_fixed());
    for (const int32_t id : {kLessFixed, kMoreFixed}) make_repeating(w, id);
    show_special(w, r);
    if (!s.count) {
        for (int32_t row = 0; row < kRows; ++row) show_row(w, row, false);
        w.hide_now(kScrollBar);
        show_no_moods(w, kMood);
        return;
    }
    if (s.count <= kRows) {
        w.hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= s.count; --row) show_row(w, row, false);
    } else {
        if (s.order.marked != -1) s.order.first = line_of(s.order, s.count);
        s.order.first = std::min(s.order.first, s.count - kRows);
        set_scroll_bar(w, kScrollBar, s.count - kRows, s.order.first);
    }
    show_lines(w, s.order.first);
    show_menu_moods(w, r);
}
void end_branch_menu() { forget_order(state().order); }
void on_branch_menu_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    switch (note) {
    case gui::Note::Button: {
        leave_dialog(g);
        Restaurant& r = *g.shown_restaurant();
        if (id == kHelp) show_help(g, kHelpWasRead, "fi_speisekarte.txt", texts()[text_id::kMenu], nullptr);
        else if (id == kSpecial) choose_special(g, r);
        else if (id >= kOrders && id <= kLastOrder) {
            s.sorted_by = id - kOrders;
            if (s.order.marked != -1) {                     // otherwise the old order stays, with the new numbers
                s.count = s.company->recipes_on_menu();
                sort_menu(r);
                if (s.count > kRows) s.order.first = std::min(line_of(s.order, s.count), s.count - kRows);
                w.set_value(kScrollBar, s.order.first * kLine);
            }
            show_lines(w, s.order.first);
        } else if (id >= kLines && id < kLines + kRows) {
            for (int32_t row = 0; row < kRows; ++row) w.press(kLines + row, false);
            w.press(id, true);
            Recipe* const recipe = s.company->recipe_on_menu(s.order.positions[s.order.first + id - kLines]);
            g.main_window()->notify(kRecipeChosen, gui::Note::Answer, address_of(recipe));
        } else if (id == kLessFixed || id == kMoreFixed) {
            r.margin_fixed() = std::clamp(r.margin_fixed() + (id == kMoreFixed ? 1 : -1), 0, kMostFixed);
            print(w, kFixed, "%d $", r.margin_fixed());
            prices_changed(w, r, true);
        }
        break;
    }
    case gui::Note::Slider: case gui::Note::SliderChanged:  // was let go, or moves
        leave_dialog(g);
        if (id == kScrollBar) {
            if (note == gui::Note::Slider) s.order.first = int32_t(value) / kLine;
            else show_lines(w, int32_t(value) / kLine);
        } else if (id == kMargin) {
            Restaurant& r = *g.shown_restaurant();
            r.margin_percent() = int32_t(value);
            if (note == gui::Note::SliderChanged) print(w, kMarginText, "%d %%", int32_t(value));
            prices_changed(w, r, s.sorted_by == kByPrice);
        }
        break;
    case gui::Note::Answer:
        switch (id) {
        case kRecipeForMenuChosen: take_special(w, g, *g.shown_restaurant()); break;
        case kPricesHaveChanged: show_lines(w, s.order.first); break;
        case kMenuHasChanged: fill_branch_menu(w, false); break;
        case kOtherRestaurant: if (int32_t(value) != -1 && s.company->restaurants().at<Restaurant>(int32_t(value))) fill_branch_menu(w, false); break;
        default: break;
        }
        break;
    default: break;
    }
}
} // namespace pc2::sim
