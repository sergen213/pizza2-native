// Pages of the recipes: all of the company, and the cook who invents new ones.
#include "sim/recipe_pages.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include "sim/city.h"
#include "sim/gui_menu.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
// ---- what the pages have in common -----------------------------------------------------------------------------------------
Recipe* new_recipe(Reader* from, int32_t version) {
    auto* const recipe = static_cast<Recipe*>(host().allocate(Recipe::kBytes));
    if (!from) {
        recipe->create(false);
        return recipe;
    }
    recipe->toppings().create(0);
    recipe->vtable() = host().vtable(Class::Recipe);
    recipe->load(*from, version);
    return recipe;
}
bool save_recipe(Recipe& recipe) {
    recipe.is_changed() = 0;                                  // nothing has changed since
    bool opened = false;
    const bool saved = branch_ports().write(SavedKind::Recipe, recipe.name(), [&](Writer& to) {
        opened = true;
        to.put(kRecipeFileVersion);
        recipe.save(to, false);
    });
    enum { kCost = 1273 };                                  // on the page of the recipes
    if (gui::Window* const page = game().page().get(); opened && page) {
        char cost[32];
        std::snprintf(cost, sizeof cost, "%0.2f$", halves_up(recipe.ingredient_cost()));
        page->set_text(kCost, cost);
    }
    return saved;
}
List* choices_of_files(SavedKind kind) {
    List* const choices = new_choices();
    for (const std::string& file : branch_ports().files(kind)) add_choice(*choices, file.substr(0, file.find('.')).c_str());
    return choices;
}
bool may_delete(Game& g, Recipe& recipe, bool is_special, Deletion& answer) {
    answer = Deletion::Asked;
    if (is_special || recipe.on_menu() == 1) {
        char question[512];
        std::snprintf(question, sizeof question, texts()[text_id::kRecipeIsOnMenu], recipe.name());
        ask(g, kDeleteUsedRecipe, texts()[text_id::kRecipeInformation], question, kKeepUsedRecipe, nullptr, -1, true);
        while (!gui::ports().is_ending() && answer == Deletion::Asked && g.dialog_position() == 1) {
            window_ports().menu().run_once(false);
            constexpr uint32_t kPauseMs = 10;
            gui::ports().wait_for_input(kPauseMs);
        }
    }
    return g.dialog_position() && answer != Deletion::No;
}
bool has_name(Recipe& recipe, const char* name) { return !std::strcmp(recipe.name(), name); }
void remove_from_restaurants(Company& company, Recipe* recipe) {
    for (int32_t i = 0, n = company.restaurants().count; i < n; ++i)
        if (auto* const r = company.restaurants().at<Restaurant>(i); r && r->own_pizza().get() == recipe) r->remove_own_pizza();
}
void show_recipe_moods(gui::Window& w, int32_t id, Recipe* recipe) {
    if (recipe) show_moods(w, id, texts()[text_id::kRecipeRating], [recipe](int32_t group) { return recipe->rating_of(group); });
    else show_no_moods(w, id);
}

// ---- the recipes of the company ---------------------------------------------------------------------------------------------
namespace {
namespace book {
enum { kScrollBar = 1064, kTitle = 1101, kLoad = 1107, kSave = 1108, kDelete = 1109, kLines = 1121, kMood = 1264, kCost = 1273, kBest, kSold, kPrices = 1285,
    kHelp = 8000 };
constexpr int32_t kRows = 8, kNames[kRows] = {1277, 1278, 1279, 1280, 1281, 1282, 1283, 1293};

auto& state() { return branch_views().book; }
void sort_book(int32_t count) {
    const List& recipes = own_company(game()).recipes();
    sort_positions(state().order, count, [&](int32_t a, int32_t b) { return compare_names(recipes.at<Recipe>(a)->name(), recipes.at<Recipe>(b)->name()); });
}
void show_lines(gui::Window& w, int32_t first) {
    const List& recipes = own_company(game()).recipes();
    const RecipeOrder& order = state().order;
    if (recipes.count <= kRows) first = 0;
    for (int32_t row = 0, n = std::min(recipes.count, kRows); row < n; ++row) {
        const int32_t position = order.positions[first + row];
        w.press(kLines + row, position == order.marked);
        auto& recipe = *recipes.at<Recipe>(position);
        w.set_text(kNames[row], recipe.name());
        print(w, kPrices + row, "%0.2f $", halves_up(recipe.cost()));
    }
}
void show_numbers(gui::Window& w) {
    Recipe* const recipe = game().shown_recipe().get();
    if (!recipe) return;
    print(w, kCost, "%0.2f$", halves_up(recipe->ingredient_cost()));
    print(w, kBest, "%d $", int32_t(recipe->best_daily_revenue(kAll)));
    print(w, kSold, "%d", recipe->sold(kAll, nullptr, kAll));
}
void press_line(gui::Window& w, int32_t button) {
    for (int32_t row = 0; row < kRows; ++row) w.press(kLines + row, false);
    w.press(button, true);
}
void take_line(gui::Window& w, Game& g, int32_t button) {
    RecipeOrder& order = state().order;
    press_line(w, button);
    order.marked = order.positions[order.first + button - kLines];
    Recipe* const recipe = own_company(g).recipes().at<Recipe>(order.marked);
    g.shown_recipe() = recipe;
    g.main_window()->notify(kShowRecipe, gui::Note::Answer, uint32_t(order.marked));
    show_numbers(w);
    show_recipe_moods(w, kMood, recipe);
}
void show_marked(gui::Window& w, Game& g) {
    const int32_t marked = state().order.marked;
    g.shown_recipe() = own_company(g).recipes().at<Recipe>(marked);
    g.main_window()->notify(kShowRecipe, gui::Note::Answer, uint32_t(marked));
    fill_recipe_book(w);
}
void ask_for_deletion(Game& g) { ask(g, kDeleteRecipe, texts()[text_id::kAttention], texts()[text_id::kReallyDeleteRecipe], kNoAnswer, nullptr, -1, false); }
// The recipe leaves the list, but it stays in memory.
bool delete_marked(Game& g) {
    int32_t& marked = state().order.marked;
    Company& company = own_company(g);
    if (!company.recipes().at<Recipe>(marked)) return false;    // somebody else was faster; the original crashes
    auto& recipe = *company.recipes().at<Recipe>(marked);
    const bool is_special = company.is_special(&recipe);
    if (!may_delete(g, recipe, is_special, state().answer)) return false;
    company.recipes().remove(marked);
    if (is_special) remove_from_restaurants(company, &recipe);
    marked = std::max(marked - 1, 0);
    return true;
}
void delete_line(gui::Window& w, Game& g) {
    RecipeOrder& order = state().order;
    const List& recipes = own_company(g).recipes();
    int32_t line = line_of(order, recipes.count);
    if (!delete_marked(g)) return;
    const int32_t count = recipes.count;
    sort_book(count);
    if (line == count) --line;
    order.marked = line < 0 ? 0 : order.positions[line];
    show_marked(w, g);
}
void ask_for_file(Game& g) {
    state().files = choices_of_files(SavedKind::Recipe);
    if (state().files->count)
        choose_from_list(g, kRecipeFileChosen, texts()[text_id::kRecipeInformation], texts()[text_id::kOpenRecipe], state().files.get(), 0, nullptr);
    else show_message(g, kHelpWasRead, texts()[text_id::kRecipeInformation], texts()[text_id::kNoSavedRecipes], nullptr);
}
enum class Loaded { No, Yes, NameExists };
Loaded load(Game& g, int32_t number) {
    const auto files = branch_ports().files(SavedKind::Recipe);
    if (number < 0 || size_t(number) >= files.size()) return Loaded::No;
    Recipe* recipe = nullptr;
    const bool read = branch_ports().read(SavedKind::Recipe, files[size_t(number)].c_str(), [&](Reader& from) {
        int32_t& version = branch_ports().file_version();
        from.get(version);
        if (version < kOldestRecipeFile || version > kRecipeFileVersion) return false;
        recipe = new_recipe(&from, version);
        return true;
    });
    if (!read) return Loaded::No;
    List& recipes = own_company(g).recipes();
    for (int32_t i = 0; i < recipes.count; ++i) if (has_name(*recipes.at<Recipe>(i), recipe->name())) return Loaded::NameExists;
    recipes.add(recipe);
    return Loaded::Yes;
}
} // namespace book
} // namespace
void fill_recipe_book(gui::Window& w) {
    using namespace book;
    Game& g = game();
    RecipeOrder& order = book::state().order;
    branch_ports().at_end(w, PageEnd::RecipeBook);
    Company& company = own_company(g);
    const int32_t count = company.recipes().count;
    sort_book(count);
    order.marked = company.position_of_recipe(g.shown_recipe().get());
    if (order.marked < 0 && count > 0) {
        g.shown_recipe() = company.recipes().at<Recipe>(0);
        order.marked = company.position_of_recipe(g.shown_recipe().get());
    }
    const bool any = count != 0;
    constexpr int32_t kAboutRecipe[] = {1064, 1108, 1109, 1273, 1274, 1275, 1102, 1105, 1106};    // the scroll bar, two buttons, three figures and their labels
    for (const int32_t id : kAboutRecipe) w.show(id, any);
    order.first = 0;
    for (int32_t row = 0; row < kRows; ++row) for (const int32_t id : {kLines + row, kPrices + row, kNames[row]}) w.show(id, any);
    if (any) {
        if (count <= kRows) {
            w.hide_now(kScrollBar);
            for (int32_t row = kRows - 1; row >= count; --row) for (const int32_t id : {kLines + row, kPrices + row, kNames[row]}) w.hide_now(id);
        } else {
            order.first = std::min(line_of(order, count), count - kRows);
            set_scroll_bar(w, kScrollBar, count - kRows, order.first);
        }
        show_lines(w, order.first);
        show_numbers(w);
        show_recipe_moods(w, kMood, g.shown_recipe().get());
    } else show_no_moods(w, kMood);
    w.set_text(kTitle, texts()[text_id::kRecipeInformation]);
}
void end_recipe_book() { forget_order(branch_views().book.order); }
void on_recipe_book_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace book;
    Game& g = game();
    auto& s = book::state();
    const bool is_line = id >= kLines && id < kLines + kRows;
    switch (note) {
    case gui::Note::Button:
        leave_dialog(g);
        if (id == kDelete) ask_for_deletion(g);
        else if (id == kLoad) ask_for_file(g);
        else if (id == kSave) {
            Recipe* const marked = own_company(g).recipes().at<Recipe>(s.order.marked);
            if (!marked) break;                             // there is none any more; the original crashes
            const char* const name = marked->name();
            if (branch_ports().exists(SavedKind::Recipe, name)) {
                char question[256];
                std::snprintf(question, sizeof question, texts()[text_id::kRecipeFileExists], name);
                ask(g, kSaveRecipe, texts()[text_id::kAttention], question, kNoAnswer, nullptr, -1, false);
            } else w.notify(kSaveRecipe, gui::Note::Answer, 1);
        } else if (is_line) {
            s.clicked = id;
            take_line(w, g, id);
        } else if (id == kHelp) show_help(g, kHelpWasRead, "re_info.txt", texts()[text_id::kRecipeInformation], nullptr);
        break;
    case gui::Note::RightButtonDown:
        if (!is_line) break;
        s.clicked = id;
        take_line(w, g, id);
        ask_for_deletion(g);
        break;
    case gui::Note::Slider: case gui::Note::SliderChanged:  // was let go, or moves
        leave_dialog(g);
        if (id != kScrollBar) break;
        if (note == gui::Note::Slider) s.order.first = int32_t(value) / kLine;
        else show_lines(w, int32_t(value) / kLine);
        break;
    case gui::Note::Answer:
        switch (id) {
        case kDeleteRecipe: delete_line(w, g); break;
        case kSaveRecipe: {                                 // looks wrong: the one in the editor, not the marked one
            if (!branch_views().editor.recipe) break;       // there is none any more; the original crashes
            const bool saved = save_recipe(*branch_views().editor.recipe);
            show_message(g, kHelpWasRead, texts()[saved ? text_id::kRecipeInformation : text_id::kAttention],
                texts()[saved ? text_id::kRecipeWasSaved : text_id::kRecipeNotSaved], nullptr);
            break;
        }
        case kRecipeFileChosen:
            switch (load(g, g.dialog_position())) {
            case Loaded::No: show_message(g, kHelpWasRead, texts()[text_id::kAttention], texts()[text_id::kRecipeNotOpened], nullptr); break;
            case Loaded::Yes: show_message(g, kRecipeLoaded, texts()[text_id::kRecipeInformation], texts()[text_id::kRecipeWasOpened], nullptr); break;
            case Loaded::NameExists: show_message(g, kHelpWasRead, texts()[text_id::kRecipeInformation], texts()[text_id::kRecipeNameIsTaken], nullptr); break;
            }
            break;
        case kRecipeLoaded:
            s.order.marked = own_company(g).recipes().count - 1;
            show_marked(w, g);
            break;
        case kDeleteUsedRecipe: s.answer = Deletion::Yes; break;
        case kKeepUsedRecipe: s.answer = Deletion::No; break;
        case kShowRecipe: fill_recipe_book(w); break;
        case kClickNewRecipe: take_line(w, g, s.clicked); break;
        case kClickAddRecipe: ask_for_file(g); break;
        case kMoneyHasChanged: show_numbers(w); break;
        default: break;
        }
        break;
    default: break;
    }
}
void save_recipe_book_view(Writer& to) {
    to.put(branch_views().book.order.marked);
    to.put(branch_views().book.order.first);
}
void load_recipe_book_view(Reader& from) {
    from.get(branch_views().book.order.marked);
    from.get(branch_views().book.order.first);
}

// ---- the cook who invents recipes ----------------------------------------------------------------------------------------------
namespace {
namespace inventor {
enum { kInvents = 1076, kChoosesMenu, kPrecision = 1078, kBestPrecision = 1080, kGroups = 1115, kLastGroup = 1121, kMood = 1257, kTourists = 1284,
    kHelp = 8000 };
constexpr int32_t kTouristGroup = guest_group::Tourists, kLevelForAutomatic = 3;
constexpr uint16_t kLowByte = 0xff;

auto& state() { return branch_views().inventor; }
double price_of(int32_t group) {
    constexpr float kPrices[kGuestGroups] = {10, 15, 20, 25, 12, 17, 22, 27}, kFactors[] = {1, 1.5f, 2.1f};
    return double(kPrices[group]) * kFactors[state().precision];
}
void show_prices(gui::Window& w) {
    constexpr int32_t kPriceTexts[kGuestGroups] = {1282, 1281, 1280, 1277, 1276, 1275, 1274, 1286};
    for (int32_t group = 0; group < kGuestGroups; ++group) print(w, kPriceTexts[group], "%0.2f$", halves_up(price_of(group)));
}
void set_automatic(Company& company, uint16_t what, bool on) {
    if (on) company.automatic() = uint16_t(company.automatic() | what);
    else company.automatic() = uint16_t(company.automatic() & kLowByte & ~what);
}
void offer(gui::Window& w, Game& g, int32_t group) {
    if (group == kTouristGroup) w.press(kTourists, false);
    else for (int32_t id = kGroups; id <= kLastGroup; ++id) w.press(id, false);
    auto& s = state();
    s.group = group;
    s.price = float(price_of(group));
    char question[256];
    std::snprintf(question, sizeof question, texts()[text_id::kReallyInventRecipe], texts()[text_id::kFirstGuestGroup + group], halves_up(price_of(group)));
    ask(g, kInventRecipe, texts()[text_id::kRecipeCook], question, kNoAnswer, nullptr, -1, false);
}
void invent(gui::Window& w, Game& g) {
    const auto& s = state();
    Company& company = own_company(g);
    auto* const recipe = static_cast<Recipe*>(host().allocate(Recipe::kBytes));
    recipe->invent(company.number(), s.group, s.precision, s.city, Recipe::Unknown);
    company.recipes().add(recipe);
    company.pay(Expense::Planning, s.price, false, kAll);
    g.main_window()->notify(kShowRecipe, gui::Note::Answer, uint32_t(company.position_of_recipe(recipe)));
    show_recipe_moods(w, kMood, recipe);
}
} // namespace inventor
} // namespace
void fill_automatic_recipes(gui::Window& w) {
    using namespace inventor;
    Game& g = game();
    auto& s = inventor::state();
    s.city = g.current_city();
    const uint16_t automatic = own_company(g).automatic();
    w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 3>{kPrecision, kPrecision + 1, kPrecision + 2});
    w.press(kPrecision + s.precision, true);
    w.add_group(gui::Group::Kind::OneDownOrNone, std::array{1115, 1116, 1117, 1118, 1119, 1120, 1121, int32_t(kTourists)});
    show_prices(w);
    w.press(kInvents, automatic & Company::kInventsRecipes);
    w.press(kChoosesMenu, automatic & Company::kChoosesMenu);
    constexpr int32_t kOfAutomatic[] = {1076, 1077, 1085, 1086, 1087};      // two buttons and their labels
    if (g.played_city().headquarters_level()[g.own_player_company()] < kLevelForAutomatic) for (const int32_t id : kOfAutomatic) w.show(id, false);
    show_recipe_moods(w, kMood, g.shown_recipe().get());
}
void on_automatic_recipes_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace inventor;
    Game& g = game();
    if (note == gui::Note::Button) {
        leave_dialog(g);
        if (id == kInvents) set_automatic(own_company(g), Company::kInventsRecipes, value == 1);
        else if (id == kChoosesMenu) set_automatic(own_company(g), Company::kChoosesMenu, value == 1);
        else if (id >= kPrecision && id <= kBestPrecision) {
            inventor::state().precision = id - kPrecision;
            show_prices(w);
        } else if (id >= kGroups && id <= kLastGroup) offer(w, g, id - kGroups);
        else if (id == kTourists) offer(w, g, kTouristGroup);
        else if (id == kHelp) show_help(g, kHelpWasRead, "re_rezeptekoch.txt", texts()[text_id::kRecipeCook], nullptr);
    } else if (note == gui::Note::Answer) {
        if (id == kInventRecipe) invent(w, g);
        else if (id == kShowRecipe && g.shown_recipe()) show_recipe_moods(w, kMood, g.shown_recipe().get());
    }
}
void save_automatic_recipes_view(Writer& to) {
    to.put(branch_views().inventor.precision);
    to.put(branch_views().inventor.city);
}
void load_automatic_recipes_view(Reader& from) {
    from.get(branch_views().inventor.precision);
    from.get(branch_views().inventor.city);
}
} // namespace pc2::sim
