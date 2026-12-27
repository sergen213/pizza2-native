// Page of the recipes that are on the menu of all restaurants.
#include "sim/recipe_pages.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
enum { kScrollBar = 1064, kLoad = 1107, kSave = 1108, kLines = 1127, kMood = 1269, kAdd = 1283, kTakeOff = 1284, kLastLine = 1285, kByShare = 1292,
    kByCost = 1293, kShareName = 1295, kCostName,
       kFirstName = 1307 /* the next ones above it */, kHelp = 8000 };
constexpr int32_t kRows = 8, kMostRecipes = 20;
constexpr int32_t kButtons[kRows] = {1127, 1128, 1129, 1130, 1131, 1132, 1133, kLastLine}, kPrices[kRows] = {1312, 1313, 1314, 1315, 1308, 1309, 1310, 1311};
constexpr int32_t kNoRecipe = -1, kNeedsMenu = 7;           // step of the tutorial

auto& state() { return branch_views().card; }
int32_t count_recipes(Game& g) { return own_company(g).recipes_on_menu(); }
Recipe* recipe_at(Game& g, int32_t position) { return own_company(g).recipe_on_menu(position); }
double value_of(Game& g, Recipe& recipe) { return state().by_cost ? recipe.ingredient_cost() : own_company(g).sales_share(&recipe, kAll); }
void sort_card(Game& g, int32_t count) {
    sort_recipes(state().order, count, [&](int32_t position) { return value_of(g, *recipe_at(g, position)); });
}
void show_row(gui::Window& w, int32_t row, bool shown) {
    for (const int32_t id : {kPrices[row], kButtons[row], kFirstName - row}) {
        if (shown) w.show(id, true);
        else w.hide_now(id);
    }
}
void show_lines(gui::Window& w, Game& g, int32_t first) {
    const RecipeOrder& order = state().order;
    const int32_t count = count_recipes(g);
    if (count <= kRows) first = 0;
    for (int32_t row = 0, n = std::min(count, kRows); row < n; ++row) {
        const int32_t position = order.positions[first + row];
        w.press(kButtons[row], position == order.marked);
        Recipe& recipe = *recipe_at(g, position);
        w.set_text(kFirstName - row, recipe.name());
        print(w, kPrices[row], "%0.2f", halves_up(value_of(g, recipe)));
    }
}
// All pages show the recipe at the marked position of the menu.
void show_marked(Game& g) {
    g.shown_recipe() = recipe_at(g, state().order.marked);
    g.main_window()->notify(kShowRecipe, gui::Note::Answer, uint32_t(own_company(g).position_of_recipe(g.shown_recipe().get())));
}
void take_line(gui::Window& w, Game& g, int32_t row) {
    RecipeOrder& order = state().order;
    for (const int32_t button : kButtons) w.press(button, false);
    w.press(kButtons[row], true);
    order.marked = order.positions[order.first + row];
    show_marked(g);
}
void sort_by(gui::Window& w, Game& g, bool cost) {
    auto& s = state();
    s.by_cost = cost;
    if (s.order.marked == kNoRecipe) return;
    const int32_t count = count_recipes(g);
    sort_card(g, count);
    const int32_t line = line_of(s.order, count);
    if (count > kRows) s.order.first = std::min(line, count - kRows);
    w.set_value(kScrollBar, s.order.first * kLine);
    show_lines(w, g, s.order.first);
}
void tell(Game& g, int title, int text) { show_message(g, kHelpWasRead, texts()[title], texts()[text], nullptr); }
void choose_recipe(Game& g) {
    const List& recipes = own_company(g).recipes();
    if (!recipes.count) return tell(g, text_id::kMenu, text_id::kNoRecipesAtAll);
    Ptr<List>& choices = state().choices;
    choices = new_choices();
    for (int32_t i = 0, n = recipes.count; i < n; ++i) if (auto& recipe = *recipes.at<Recipe>(i); !recipe.on_menu() && recipe.weight() > 0)
        add_choice(*choices, recipe.name(), uint32_t(i));
    if (choices->count) choose_from_list(g, kRecipeForMenuChosen, texts()[text_id::kMenu], texts()[text_id::kChooseRecipeOfMenu], choices.get(), 0, nullptr);
    else {
        window_ports().remove(reinterpret_cast<Object*>(choices.get()));
        tell(g, text_id::kMenu, text_id::kAllRecipesOnMenu);
    }
}
void choose_from_menu(Game& g) {
    const List& recipes = own_company(g).recipes();
    Ptr<List>& choices = state().choices;
    choices = new_choices();
    for (int32_t i = 0, n = recipes.count; i < n; ++i) if (auto& recipe = *recipes.at<Recipe>(i); recipe.on_menu() == 1)
        add_choice(*choices, recipe.name(), uint32_t(i));
    choose_from_list(g, kRecipeTakenOff, texts()[text_id::kMenu], texts()[text_id::kChooseRecipeOfMenu], choices.get(), 0, nullptr);
}
void choose_file(Game& g) {
    Ptr<List>& choices = state().choices;
    choices = choices_of_files(SavedKind::Menu);
    if (choices->count) choose_from_list(g, kMenuFileChosen, texts()[text_id::kMenu], texts()[text_id::kChooseMenu], choices.get(), 0, nullptr);
    else tell(g, text_id::kMenu, text_id::kNoMenu);
}
void ask_to_take_off(Game& g) { ask(g, kTakeOffMenu, texts()[text_id::kMenu], texts()[text_id::kReallyTakeOffMenu], kNoAnswer, nullptr, -1, false); }
void put_on(gui::Window& w, Game& g, int32_t number) {
    Company& company = own_company(g);
    auto* const recipe = company.recipes().at<Recipe>(number);
    company.put_on_menu(recipe, true);
    sort_card(g, count_recipes(g));
    if (tutorial_waits_at(g, kNeedsMenu)) finish_tutorial_step(g);
    state().order.marked = company.menu_position_of(recipe);
    show_marked(g);
    fill_menu_card(w, false);
}
void take_off(gui::Window& w, Game& g) {
    auto& s = state();
    Company& company = own_company(g);
    const int32_t count = count_recipes(g);
    int32_t line = line_of(s.order, count, company.menu_position_of(recipe_at(g, s.removed)));
    company.put_on_menu(recipe_at(g, s.removed), false);
    sort_card(g, count - 1);
    if (line == count - 1) --line;
    s.order.marked = line < 0 ? 0 : s.order.positions[line];
    show_marked(g);
    fill_menu_card(w, false);
}
bool save_menu(Game& g, const char* name) {
    const List& recipes = own_company(g).recipes();
    const int32_t count = recipes.count;
    return branch_ports().write(SavedKind::Menu, name, [&](Writer& to) {
        to.put(kRecipeFileVersion);
        int32_t listed = 0;
        for (int32_t i = 0; i < count; ++i) listed += recipes.at<Recipe>(i)->on_menu() == 1;
        to.put(listed);
        for (int32_t i = 0; i < count; ++i) if (auto& recipe = *recipes.at<Recipe>(i); recipe.on_menu() == 1) recipe.save(to, false);
    });
}
// The recipes of the file replace those with the same names.
bool load_menu(Game& g, int32_t number) {
    const auto files = branch_ports().files(SavedKind::Menu);
    if (number < 0 || size_t(number) >= files.size()) return false;
    Company& company = own_company(g);
    List& recipes = company.recipes();
    bool locked = false, accepted = false;
    const bool read = branch_ports().read(SavedKind::Menu, files[size_t(number)].c_str(), [&](Reader& from) {
        const int32_t old_count = recipes.count;
        g.lock(false);
        locked = true;
        int32_t& version = branch_ports().file_version();
        from.get(version);
        if (version < kOldestRecipeFile || version > kRecipeFileVersion) return false;
        accepted = true;
        remove_toppings(*g.main_window());
        for (int32_t i = 0; i < old_count; ++i) company.put_on_menu(recipes.at<Recipe>(i), false);
        for (int32_t left = from.get<int32_t>(); left > 0; --left) {
            Recipe* const recipe = new_recipe(&from, version);
            for (int32_t i = 0; i < old_count; ++i) if (Recipe* const old = recipes.at<Recipe>(i); has_name(*old, recipe->name())) {
                company.remove_recipe(old);
                break;
            }
            recipes.add(recipe);
            company.put_on_menu(recipe, true);
        }
        return true;
    });
    if (accepted) company.menu_changed();
    if (locked) g.unlock();
    return read;
}
} // namespace

void fill_menu_card(gui::Window& w, bool is_new) {
    Game& g = game();
    auto& s = state();
    branch_ports().at_end(w, PageEnd::MenuCard);
    Company& company = own_company(g);
    const int32_t count = count_recipes(g);
    std::strcpy(s.name, texts()[text_id::kSpace]);
    s.order.marked = kNoRecipe;
    sort_card(g, count);
    Recipe* const shown = g.shown_recipe().get();
    if (shown && shown->on_menu() == 1) s.order.marked = company.menu_position_of(shown);
    constexpr int32_t kOnlyWithRecipes[] = {kScrollBar, kByShare, kByCost, kTakeOff, kCostName, kShareName, kSave};
    for (const int32_t id : kOnlyWithRecipes) w.show(id, true);
    for (int32_t row = 0; row < kRows; ++row) show_row(w, row, true);
    s.order.first = 0;
    if (is_new) w.add_group(gui::Group::Kind::OneDown, std::array{int32_t(kByShare), int32_t(kByCost)});
    if (!count) {
        for (int32_t row = 0; row < kRows; ++row) show_row(w, row, false);
        for (const int32_t id : kOnlyWithRecipes) w.hide_now(id);
        show_no_moods(w, kMood);
    } else {
        if (count <= kRows) {
            w.hide_now(kScrollBar);
            for (int32_t row = kRows - 1; row >= count; --row) show_row(w, row, false);
        } else {
            if (s.order.marked != kNoRecipe) s.order.first = line_of(s.order, count);
            s.order.first = std::min(s.order.first, count - kRows);
            set_scroll_bar(w, kScrollBar, count - kRows, s.order.first);
        }
        w.press(s.by_cost ? kByCost : kByShare, true);
        show_lines(w, g, s.order.first);
    }
    if (shown) show_moods(w, kMood, texts()[text_id::kMenuRating], [&](int32_t group) { return company.average_rating(group); });
    else show_no_moods(w, kMood);
}
void end_menu_card() { forget_order(state().order); }
void on_menu_card_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    Game& g = game();
    auto& s = state();
    switch (note) {
    case gui::Note::Button:
        leave_dialog(g);
        switch (id) {
        case kTakeOff:
            if (s.order.marked == kNoRecipe) break;
            s.removed = s.order.marked;
            ask_to_take_off(g);
            break;
        case kLoad: choose_file(g); break;
        case kSave:
            std::strcpy(s.name, texts()[text_id::kName]);
            ask_for_text(g, true, kMenuNamed, texts()[text_id::kMenu], texts()[text_id::kEnterName], s.name, kNoAnswer, nullptr, 0);
            break;
        case kAdd:
            if (count_recipes(g) < kMostRecipes) choose_recipe(g);
            else tell(g, text_id::kMenu, text_id::kMenuIsFull);
            break;
        case kByShare: case kByCost: sort_by(w, g, id == kByCost); break;
        case kLastLine: take_line(w, g, kRows - 1); break;
        case kHelp: show_help(g, kHelpWasRead, "re_speisekarte.txt", texts()[text_id::kMenu], nullptr); break;
        default: if (id >= kLines && id < kLines + kRows - 1) take_line(w, g, id - kLines); break;
        }
        break;
    case gui::Note::RightButtonDown:                        // not in the last line
        leave_dialog(g);
        if (id < kLines || id >= kLines + kRows - 1) break;
        take_line(w, g, id - kLines);
        s.removed = s.order.marked;
        w.notify(kTakeOffMenu, gui::Note::Answer);
        break;
    case gui::Note::Slider: case gui::Note::SliderChanged:  // was let go, or moves
        leave_dialog(g);
        if (id != kScrollBar) break;
        if (note == gui::Note::Slider) s.order.first = int32_t(value) / kLine;
        else show_lines(w, g, int32_t(value) / kLine);
        break;
    case gui::Note::Answer:
        switch (id) {
        case kRecipeTakenOff:
            s.removed = g.dialog_position();
            if (s.removed != kNoRecipe) ask_to_take_off(g);
            break;
        case kRecipeForMenuChosen: put_on(w, g, g.dialog_value()); break;
        case kMenuFileChosen:
            s.file = g.dialog_position();
            ask(g, kLoadMenu, texts()[text_id::kMenu], texts()[text_id::kReallyReplaceMenu], kNoAnswer, nullptr, -1, false);
            break;
        case kLoadMenu:
            if (!load_menu(g, s.file)) {
                tell(g, text_id::kAttention, text_id::kMenuNotLoaded);
                break;
            }
            sort_card(g, count_recipes(g));
            s.order.marked = s.order.positions[0];
            show_marked(g);
            fill_menu_card(w, false);
            break;
        case kSaveMenu: tell(g, text_id::kMenu, save_menu(g, s.name) ? text_id::kMenuWasSaved : text_id::kMenuNotSaved); break;
        case kTakeOffMenu: take_off(w, g); break;
        case kMenuNamed:
            std::strcpy(s.name, gui::pointer<const char>(value));
            if (branch_ports().exists(SavedKind::Menu, s.name))
                ask(g, kSaveMenu, texts()[text_id::kMenu], texts()[text_id::kMenuFileExists], kNoAnswer, nullptr, -1, false);
            else w.notify(kSaveMenu, gui::Note::Answer, 1);
            break;
        case kShowRecipe: fill_menu_card(w, false); break;
        case kClickNewRecipe: choose_from_menu(g); break;
        case kClickAddRecipe: choose_recipe(g); break;
        case kClickLoadMenu: choose_file(g); break;
        default: break;
        }
        break;
    default: break;
    }
}
void save_menu_card_view(Writer& to) {
    to.put(state().order.marked);
    to.put(state().by_cost);
}
void load_menu_card_view(Reader& from) {
    from.get(state().order.marked);
    from.get(state().by_cost);
}
} // namespace pc2::sim
