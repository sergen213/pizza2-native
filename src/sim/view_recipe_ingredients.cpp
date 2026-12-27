// Pages with the ingredients of a recipe, and the page about the running contest.
#include "sim/recipe_pages.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include "sim/city.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;

// ---- a table of ingredients -------------------------------------------------------------------------------------------------
namespace table {
enum { kScrollBar = 1064, kFrame = 1088, kCostName = 1106, kMood = 1255, kContestCost = 1264, kDelete = 1287,
    kButtons = 8001 /* and three texts or buttons more */ };
constexpr int32_t kRows = 11, kButtonCount = 4;
constexpr int32_t kNames[kRows] = {1265, 1268, 1271, 1270, 1280, 1277, 1276, 1273, 1281, 1286, 1285};
constexpr int32_t kValues[kRows] = {1266, 1267, 1272, 1269, 1279, 1278, 1275, 1274, 1282, 1283, 1284};

double cost_of(IngredientTable& t, int32_t ingredient) { return game().ingredient(ingredient)->price() * t.recipe->amount(ingredient) * 0.001; }
void sort(IngredientTable& t) {
    const std::span<int32_t> all(t.order, size_t(t.recipe->used_ingredients()));
    if (t.by_weight) original_sort(all, [&](int32_t a, int32_t b) {
        return t.recipe->amount(a) == t.recipe->amount(b) ? 0 : t.recipe->amount(a) > t.recipe->amount(b) ? -1 : 1;
    });
    else original_sort(all, [&](int32_t a, int32_t b) {
        const double x = cost_of(t, a), y = cost_of(t, b);
        return x == y ? 0 : x > y ? -1 : 1;
    });
}
void show_lines(gui::Window& w, IngredientTable& t, int32_t first) {
    for (int32_t row = 0, n = std::min(t.recipe->used_ingredients() - first, kRows); row < n; ++row) {
        const int32_t ingredient = t.order[first + row];
        w.set_text(kNames[row], game().ingredient(ingredient)->recipe_name());
        if (t.by_weight) print(w, kValues[row], "%dg", t.recipe->amount(ingredient));
        else print(w, kValues[row], "%0.2f $", halves_up(cost_of(t, ingredient)));
    }
}
void sort_by(gui::Window& w, IngredientTable& t, bool weight) {
    t.by_weight = weight;
    if (!t.recipe) return;                                  // it was deleted; the original crashes
    sort(t);
    show_lines(w, t, t.first);
}
void show_row(gui::Window& w, int32_t row, bool shown) {
    for (const int32_t id : {kNames[row], kValues[row]}) {
        if (shown) w.show(id, true);
        else w.hide_now(id);
    }
}
void find_ingredients(IngredientTable& t) {
    int32_t count = 0;
    for (int32_t i = 0; i < kIngredients; ++i) if (t.recipe->amount(i)) t.order[count++] = i;
    t.first = 0;
}
void fill(gui::Window& w, IngredientTable& t, int32_t cost) {
    sort(t);
    t.recipe->sum_up();
    const int32_t count = t.recipe->used_ingredients();
    constexpr int32_t kOthers[] = {kScrollBar, kFrame, kContestCost, kCostName};
    if (!count) {
        for (int32_t row = 0; row < kRows; ++row) show_row(w, row, false);
        for (const int32_t id : kOthers) w.hide_now(id);
        w.hide_now(kDelete);
        hide_all(w, kButtons, kButtonCount);
        show_no_moods(w, kMood);
        return;
    }
    for (int32_t row = 0; row < kRows; ++row) show_row(w, row, true);
    for (const int32_t id : kOthers) w.show(id, true);
    show_all(w, kButtons, kButtonCount);
    constexpr int32_t kSelectedPage = 10;                   // of a rival's recipe
    Game& g = game();
    if (g.page_number(g.view()) == kSelectedPage) w.hide_now(kDelete);
    else w.show(kDelete, true);
    if (count <= kRows) {
        w.hide_now(kScrollBar);
        for (int32_t row = kRows - 1; row >= count; --row) show_row(w, row, false);
    } else {
        t.first = std::min(t.first, count - kRows);
        set_scroll_bar(w, kScrollBar, count - kRows, t.first);
    }
    show_lines(w, t, t.first);
    print(w, cost, "%0.2f$", halves_up(t.recipe->ingredient_cost()));
    show_recipe_moods(w, kMood, t.recipe.get());
}
void scroll(gui::Window& w, IngredientTable& t, gui::Note note, uint32_t value) {
    if (note == gui::Note::Slider) t.first = int32_t(value) / kLine;                        // was let go
    else if (note == gui::Note::SliderChanged) show_lines(w, t, int32_t(value) / kLine);
}
} // namespace table
} // namespace

// ---- of the contest -------------------------------------------------------------------------------------------------------------
void fill_recipe_ingredients(gui::Window& w) {
    enum { kByWeight = 8001, kByCost };
    Game& g = game();
    IngredientTable& t = branch_views().contest_table;
    t.recipe = own_company(g).contest_recipe();
    table::find_ingredients(t);
    w.remove_groups();
    w.add_group(gui::Group::Kind::OneDown, std::array{int32_t(kByWeight), int32_t(kByCost)});
    g.main_window()->notify(kShowContestRecipe, gui::Note::Answer, address_of(t.recipe.get()));
    w.press(t.by_weight ? kByWeight : kByCost, true);
    table::fill(w, t, table::kContestCost);
}
void on_recipe_ingredients_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kByWeight = 8001, kByCost };
    Game& g = game();
    IngredientTable& t = branch_views().contest_table;
    if (note == gui::Note::Button) {
        if (id == kByWeight || id == kByCost) table::sort_by(w, t, id == kByWeight);
        else if (id == kHelp) show_help(g, kHelpWasRead, "re_wettbewerb_zutaten.txt", texts()[text_id::kRecipeIngredients], nullptr);
        return;
    }
    if (note == gui::Note::Slider) leave_dialog(g);
    if (id == table::kScrollBar) table::scroll(w, t, note, value);
}

// ---- of the recipe in the editor ----------------------------------------------------------------------------------------------------
void fill_contest_ingredients(gui::Window& w) {
    enum { kCost = 8002, kByWeight, kByCost };
    IngredientTable& t = branch_views().table;
    table::find_ingredients(t);
    w.remove_groups();
    w.add_group(gui::Group::Kind::OneDown, std::array{int32_t(kByWeight), int32_t(kByCost)});
    w.press(t.by_weight ? kByWeight : kByCost, true);
    table::fill(w, t, kCost);
}
static void delete_shown_recipe(gui::Window& w, Game& g) {
    if (!branch_views().table.recipe) return;               // somebody else was faster; the original crashes
    Company& company = own_company(g);
    Recipe& edited = *branch_views().table.recipe;
    const bool is_special = company.is_special(&edited);
    if (!may_delete(g, edited, is_special, branch_views().table_answer)) return;
    Recipe* const recipe = g.shown_recipe().get();
    company.remove_recipe(recipe);
    if (is_special) remove_from_restaurants(company, recipe);
    g.main_window()->notify(kShowRecipe, gui::Note::Answer, uint32_t(company.position_of_recipe(g.shown_recipe().get())));
    w.notify(kShowRecipe, gui::Note::Answer);
}
void on_contest_ingredients_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kByWeight = 8003, kByCost };
    Game& g = game();
    IngredientTable& t = branch_views().table;
    if (note == gui::Note::Button || note == gui::Note::Slider || note == gui::Note::SliderChanged) leave_dialog(g);
    if (note == gui::Note::Button) {
        if (id == kByWeight || id == kByCost) table::sort_by(w, t, id == kByWeight);
        else if (id == table::kDelete)
            ask(g, kDeleteRecipe, texts()[text_id::kRecipeIngredients], texts()[text_id::kReallyDeleteRecipe], kNoAnswer, nullptr, -1, false);
        else if (id == kHelp) show_help(g, kHelpWasRead, "re_zutaten.txt", texts()[text_id::kRecipeIngredients], nullptr);
    } else if (note == gui::Note::Answer) switch (id) {
    case kDeleteRecipe: delete_shown_recipe(w, g); break;
    case kDeleteUsedRecipe: branch_views().table_answer = Deletion::Yes; break;
    case kKeepUsedRecipe: branch_views().table_answer = Deletion::No; break;
    case kShowRecipe: fill_contest_ingredients(w); break;
    default: break;
    } else if (id == table::kScrollBar) table::scroll(w, t, note, value);
}

// ---- the contest ---------------------------------------------------------------------------------------------------------------------
namespace {
namespace contest {
enum { kTask = 1117, kNames = 1119, kHours = 1125 };
constexpr int32_t kButtons[kCompanies] = {8001, 1026, 1044, 1062, 1080, 1098}, kFaces[kCompanies] = {1009, 1027, 1045, 1063, 1081, 1099};
constexpr int32_t kFaceCount = 18, kTakesPart = 0;

auto& state() { return branch_views().contest; }
bool takes_part(Company* c) { return c && c->contest_entry() == kTakesPart; }
void show_hours(gui::Window& w, Game& g) { print(w, kHours, "%d %s", g.played_city().contest_hours(), texts()[text_id::kHours]); }
int32_t number_of_entrant(Game& g, int32_t position) {
    for (int32_t c = 0; c < kCompanies; ++c) if (takes_part(g.company_or_none(c)) && !position--) return c;
    return -1;
}
void show_recipe_of(Game& g, int32_t company) {
    if (company < 0) return;                                // he has left the contest while the page was open; the original crashes
    auto& s = state();
    s.company = company;
    s.recipe = g.company_or_none(company)->contest_recipe();
    if (g.shown_recipe() != s.recipe) g.main_window()->notify(kShowContestRecipe, gui::Note::Answer, address_of(s.recipe.get()));
}
} // namespace contest
} // namespace
void fill_contest_task(gui::Window& w) {
    using namespace contest;
    Game& g = game();
    auto& s = contest::state();
    // The one that was looked at in an older contest, or in another mission, does not have to take part in this one. The original then crashes.
    if (!takes_part(g.company_or_none(s.company))) s.company = number_of_entrant(g, 0);
    Company* const shown = g.company_or_none(s.company);
    s.recipe = shown ? shown->contest_recipe().get() : nullptr;
    if (s.recipe) g.main_window()->notify(kShowContestRecipe, gui::Note::Answer, address_of(s.recipe.get()));
    w.remove_groups();
    w.add_group(gui::Group::Kind::OneDown, contest::kButtons);
    w.press(contest::kButtons[0], true);
    print(w, kTask, texts()[text_id::kContestTask], texts()[text_id::kFirstGuestGroup + g.played_city().contest_group()]);
    // the original keeps those of an older contest with more entrants, and crashes when the user clicks one of them
    std::fill_n(s.entrants, kCompanies, nullptr);
    int32_t count = 0;
    for (int32_t c = 0; c < kCompanies; ++c) if (takes_part(g.company_or_none(c))) s.entrants[count++] = g.company_or_none(c);
    for (int32_t i = 0; i < kCompanies; ++i) {
        if (Company* const c = s.entrants[i].get()) {
            w.show(contest::kNames + i, true);
            w.set_text_colour(contest::kNames + i, c->colour());
            w.set_text(contest::kNames + i, c->name());
            w.show(contest::kButtons[i], true);
        } else {
            w.hide_now(contest::kNames + i);
            w.hide_now(contest::kButtons[i]);
        }
        hide_all(w, kFaces[i], kFaceCount);
    }
    show_hours(w, g);
}
void on_contest_task_event(gui::Window& w, int32_t id, gui::Note note, uint32_t) {
    using namespace contest;
    Game& g = game();
    if (note == gui::Note::Button) {
        if (id == kHelp) show_help(g, kHelpWasRead, "re_wettbewerb_info.txt", texts()[text_id::kPizzaContest], nullptr);
        for (int32_t i = 0; i < kCompanies; ++i) if (id == contest::kButtons[i]) show_recipe_of(g, number_of_entrant(g, i));
    } else if (note == gui::Note::Answer && id == kHourHasPassed) show_hours(w, g);
}
} // namespace pc2::sim
