// A pizza is made by hand: the page with the ingredients, for the company's recipes and for the contest, and the window around the pizza.
#include "sim/recipe_pages.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include "sim/animation.h"
#include "sim/city.h"
#include "sim/game_queries.h"
#include "sim/gui_cursor.h"
#include "sim/gui_menu.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/number_display.h"
#include "sim/sound.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/window_events.h"

namespace pc2::sim {
namespace {
constexpr int32_t kHelp = 8000;
constexpr int32_t kFirstTopping = 100'000;                  // their pictures in the main window
constexpr int32_t kNotHeld = -1;
constexpr int32_t kRecipePage = 2, kFirstContestPage = 6, kLastContestPage = 8, kSelectedPage = 10;

void picture_of(char (&file)[64], int32_t ingredient, int32_t cut) { std::snprintf(file, sizeof file, "zutaten\\ZA%02dA_%02d.spr", ingredient, cut); }
void add_topping(gui::Window& w, int32_t position, int32_t x, int32_t y, const char* file, uint32_t direction) {
    const int32_t id = kFirstTopping + position;
    w.add_picture(id, x, y, file);
    w.tell(id, gui::Kind::Picture, gui::Message::SetTurn, int32_t(direction));
    w.changed_all = 1;
}

// ---- the shelf -------------------------------------------------------------------------------------------------------------
namespace shelf {
enum { kScrollBar = 1064, kTitle = 1096, kPriceName = 1097, kWeightName = 1100, kMood = 1247, kPrice = 1257, kWeight, kPieces = 1261, kCut = 1273, kName,
    kPictures = 1289 };
constexpr int32_t kColumns = 3, kSeen = 12;
constexpr int32_t kKinds[] = {1259, 1260, 1073, 1075, 1077, 1076};   // buttons by kind, from kind::Vegetable on

int32_t kind_of_button(int32_t id) {
    for (int32_t i = 0; i < int32_t(std::size(kKinds)); ++i) if (kKinds[i] == id) return kind::Vegetable + i;
    return kind::None;
}
Ingredient* ingredient_at(IngredientShelf& s, int32_t position) { return s.ingredients->at<Ingredient>(position); }
// Of the held ingredient, or else of the one under the mouse; -1: none.
void show_details(gui::Window& w, IngredientShelf& s, int32_t hovered) {
    const int32_t position = s.held >= 0 ? s.held : hovered;
    Ingredient* const i = position < 0 ? nullptr : ingredient_at(s, position);
    for (const int32_t id : {int32_t(kName), int32_t(kCut), int32_t(kPrice), int32_t(kWeight), int32_t(kPriceName), int32_t(kWeightName)})
        w.show(id, i != nullptr);
    if (!i) return;
    const int32_t weight = i->weight(s.cut);
    w.set_text(kName, i->recipe_name());
    print(w, kPrice, "%0.2f $", halves_up(i->price() * weight * 0.001));
    print(w, kWeight, "%d g", weight);
    w.set_text(kCut, texts()[text_id::kFirstCut + s.cut]);
}
void show_pieces(gui::Window& w, IngredientShelf& s, int32_t first_row) {
    const int32_t count = s.ingredients->count;
    if (count <= kSeen) first_row = 0;
    for (int32_t i = 0; i < std::min(count, kSeen); ++i) {
        const int32_t position = first_row * kColumns + i;
        w.press(kPieces + i, position == s.held);
        const bool exists = position < count;
        w.show(kPictures + i, exists);
        w.show(kPieces + i, exists);
        if (!exists) continue;
        char file[64];
        std::snprintf(file, sizeof file, "zmi_%02d.spr", ingredient_at(s, position)->number());
        w.set_picture(kPictures + i, file);
    }
}
void clear(IngredientShelf& s) {
    if (s.ingredients) window_ports().remove(reinterpret_cast<Object*>(s.ingredients.get()));
    s.ingredients = nullptr;
}
void fill(gui::Window& w, IngredientShelf& s) {
    clear(s);
    s.ingredients = game().ingredients_of(uint8_t(s.kind));
    const int32_t count = s.ingredients->count;
    s.first_row = 0;
    for (int32_t i = 0; i < kSeen; ++i) for (const int32_t id : {kPictures + i, kPieces + i}) w.show(id, true);
    if (count <= kSeen) {
        w.hide_now(kScrollBar);
        for (int32_t i = kSeen - 1; i >= count; --i) for (const int32_t id : {kPictures + i, kPieces + i}) w.hide_now(id);
    } else {
        w.show(kScrollBar, true);
        s.first_row = (count < s.held + kSeen ? count - (kSeen - kColumns) : s.held) / kColumns;
        set_scroll_bar(w, kScrollBar, (count - kSeen) / kColumns + 1, s.first_row);
    }
    show_details(w, s, kNotHeld);
    show_pieces(w, s, s.first_row);
}
// Hangs a picture of the ingredient on the mouse, or takes it away.
void hang(IngredientShelf& s, int32_t position) {
    gui::MenuSystem& menu = window_ports().menu();
    if (position < 0) {
        menu.drop_cursor();
        branch_views().holds_ingredient = 0;
        return;
    }
    char file[64];
    picture_of(file, ingredient_at(s, position)->number(), s.cut);
    Sprite* const picture = menu.load_cursor(file);
    show_or_hide_tutorial(game(), false);
    if (!picture) return;
    const auto size = picture->canvas();
    s.dy = -(size.height / 2);
    s.dx = -(size.width / 2);
    menu.show_cursor(true, s.dx, s.dy);
    branch_views().holds_ingredient = 1;
    menu.cursor->turn(menu.cursor->turned(), true);
}
void drop(IngredientShelf& s) {
    if (!branch_views().holds_ingredient) return;
    gui::Window& page = *game().page();
    window_ports().menu().drop_cursor();
    branch_views().holds_ingredient = 0;
    s.held = kNotHeld;
    show_details(page, s, kNotHeld);
    for (int32_t i = 0; i < kSeen; ++i) page.press(kPieces + i, false);
}
// The held ingredient becomes a topping. Those that were taken back are gone for good.
void place(IngredientShelf& s, int32_t x, int32_t y) {
    gui::Window& pizza = *game().main_window();
    const gui::MenuSystem& menu = window_ports().menu();
    Recipe& recipe = *s.recipe;
    List& toppings = recipe.toppings();
    recipe.is_changed() = 1;
    for (int32_t i = toppings.count - 1; i >= 0; --i) {
        auto* const topping = toppings.at<Topping>(i);
        if (topping->removed() != 1) continue;
        pizza.remove(kFirstTopping + i);
        window_ports().remove(topping);
        toppings.remove(i);
    }
    const int32_t number = ingredient_at(s, s.held)->number();
    const int32_t position = toppings.count;
    auto& topping = *static_cast<Topping*>(host().allocate(Topping::kSize));
    topping.create();
    topping.left() = s.dx + x;
    topping.top() = s.dy + y;
    topping.cut() = uint8_t(s.cut);
    topping.ingredient() = uint8_t(number - 1);
    topping.kind() = uint8_t(s.kind);
    topping.direction() = uint8_t(menu.cursor->turned());
    toppings.add(&topping);
    recipe.sum_up();
    recipe.cost() = float(recipe.ingredient_cost());
    s.placed = toppings.count;
    char file[64];
    picture_of(file, number, s.cut);
    add_topping(pizza, position, s.dx + x, s.dy + y, file, menu.cursor->turned());
    pizza.set_feels_mouse(kFirstTopping + position, false);
}
void change_cut(gui::Window& w, IngredientShelf& s, int32_t by) {
    if (!branch_views().holds_ingredient || s.cut + by < 0 || s.cut + by >= kCuts) return;
    s.cut += by;
    window_ports().menu().drop_cursor();
    hang(s, s.held);
    show_details(w, s, s.held);
}
bool take_back(IngredientShelf& s) {
    if (s.placed <= 0) return false;
    --s.placed;
    game().main_window()->hide_now(kFirstTopping + s.placed);
    s.recipe->toppings().at<Topping>(s.placed)->removed() = 1;
    s.recipe->is_changed() = 1;
    return true;
}
bool repeat(IngredientShelf& s) {
    if (s.placed >= s.recipe->toppings().count) return false;
    s.recipe->toppings().at<Topping>(s.placed)->removed() = 0;
    s.recipe->is_changed() = 1;
    game().main_window()->show(kFirstTopping + s.placed, true);
    ++s.placed;
    return true;
}
void take_kind(gui::Window& w, IngredientShelf& s, int32_t kind) {
    s.kind = kind;
    s.held = kNotHeld;
    hang(s, kNotHeld);
    fill(w, s);
}
void prepare(gui::Window& w, IngredientShelf& s, bool with_groups) {
    if (with_groups) w.add_group(gui::Group::Kind::OneDown, kKinds);
    w.press(kKinds[s.kind - kind::Vegetable], true);
    std::array<int32_t, kSeen> pieces;
    for (int32_t i = 0; i < kSeen; ++i) pieces[size_t(i)] = kPieces + i;
    if (with_groups) w.add_group(gui::Group::Kind::OneDownOrNone, pieces);
}
void prepare_pieces(gui::Window& w) {
    for (int32_t i = 0; i < kSeen; ++i) w.set_feels_mouse(kPictures + i, false);
    for (int32_t i = 0; i < kSeen; ++i) w.set_help(kPieces + i, true, nullptr);
}
// What both pages do with the shelf. False: it is something else.
bool on_event(gui::Window& w, IngredientShelf& s, int32_t id, gui::Note note, uint32_t value) {
    const bool is_piece = id >= kPieces && id < kPieces + kSeen;
    const int32_t position = s.first_row * kColumns + id - kPieces;
    switch (note) {
    case gui::Note::Button:
        if (const int32_t kind = kind_of_button(id)) take_kind(w, s, kind);
        else if (is_piece) {
            s.held = value == 1 ? position : kNotHeld;
            s.cut = 0;
            hang(s, s.held);
            show_details(w, s, kNotHeld);
        } else return false;
        return true;
    case gui::Note::Hover: if (is_piece && s.held == kNotHeld) show_details(w, s, position); return true;
    case gui::Note::HoverLeave: if (is_piece && s.held == kNotHeld) show_details(w, s, kNotHeld); return true;
    case gui::Note::Slider:                                 // was let go
        leave_dialog(game());
        if (id == kScrollBar) s.first_row = int32_t(value) / kLine;
        return true;
    case gui::Note::SliderChanged:
        leave_dialog(game());
        if (id != kScrollBar) return true;
        drop(s);
        show_pieces(w, s, int32_t(value) / kLine);
        return true;
    case gui::Note::Answer:
        switch (id) {
        case kCutFiner: change_cut(w, s, 1); return true;
        case kCutCoarser: change_cut(w, s, -1); return true;
        case kDropIngredient: drop(s); return true;
        default: return false;
        }
    default: return false;
    }
}
} // namespace shelf
IngredientShelf& editor() { return branch_views().editor; }
IngredientShelf& contest_editor() { return branch_views().contest_editor; }
constexpr int32_t kIngredientFalls = 9;                     // sound
void rate(Game& g, Recipe& recipe) {
    recipe.sum_up();
    recipe.rate(g.own_player_company());
}
} // namespace

void drop_ingredient_in_editor(int32_t x, int32_t y) { shelf::place(editor(), x, y); }
void drop_ingredient_in_contest(int32_t x, int32_t y) { shelf::place(contest_editor(), x, y); }
void remove_toppings(gui::Window& w) { for (int32_t id = kFirstTopping; w.find(id); ++id) w.remove(id); }
void forget_recipe(Recipe* recipe) {
    if (editor().recipe.get() == recipe) editor().recipe = nullptr;
    if (game().shown_recipe().get() == recipe) game().shown_recipe() = nullptr;
}
void make_name_unique(int32_t company, char* name, const char* wish) {
    char unique[256];
    std::snprintf(unique, sizeof unique, "%s", wish);
    const List& recipes = game().company(company)->recipes();
    const auto exists = [&] {
        for (int32_t i = 0; i < recipes.count; ++i) if (has_name(*recipes.at<Recipe>(i), unique)) return true;
        return false;
    };
    for (int32_t number = 2; exists(); ++number) std::snprintf(unique, sizeof unique, "%s %d", wish, number);
    std::strcpy(name, unique);
}

// ---- recipes of the company ---------------------------------------------------------------------------------------------------
namespace {
namespace create {
using namespace shelf;
enum { kRename = 1256, kSave = 1287, kNew = 1288 };
constexpr int32_t kNeedsRecipe = 6;                         // step of the tutorial

void start_new_recipe(gui::Window& w, Game& g) {
    drop(editor());
    remove_toppings(*g.main_window());
    Recipe* const recipe = new_recipe(nullptr, 0);
    editor().recipe = recipe;
    make_name_unique(g.own_player_company(), recipe->name(), texts()[text_id::kNamelessPizza]);
    own_company(g).recipes().add(recipe);
    g.shown_recipe() = recipe;
    g.main_window()->notify(kNameHasChanged, gui::Note::Answer, 1);
    fill_create_recipe(w, false);
    branch_views().new_recipe_is_empty = 1;
}
void tell(Game& g, int title, int text) { show_message(g, kHelpWasRead, texts()[title], texts()[text], nullptr); }
void ask_for_name(Game& g) {
    if (!editor().recipe) return;                           // it was deleted; the original crashes
    char name[64];
    std::snprintf(name, sizeof name, "%s", editor().recipe->name());
    ask_for_text(g, false, kRecipeNamed, texts()[text_id::kCreateRecipes], texts()[text_id::kEnterName], name, kNoAnswer, nullptr, 0);
}
void save(gui::Window& w, Game& g) {
    Recipe& recipe = *editor().recipe;
    if (tutorial_waits_at(g, kNeedsRecipe)) {
        if (recipe.toppings().count < 2) return tell(g, text_id::kAttention, text_id::kNeedsTwoToppings);
        Company& company = own_company(g);
        if (company.recipes().count == company.recipes_on_menu()) return tell(g, text_id::kAttention, text_id::kCreateNewRecipe);
    }
    rate(g, recipe);
    show_recipe_moods(w, kMood, &recipe);
    if (!branch_ports().exists(SavedKind::Recipe, recipe.name())) {
        w.notify(kSaveRecipe, gui::Note::Answer, 1);
        return;
    }
    char question[256];
    std::snprintf(question, sizeof question, texts()[text_id::kRecipeFileExists], recipe.name());
    ask(g, kSaveRecipe, texts()[text_id::kAttention], question, kNoAnswer, nullptr, -1, false);
}
void rename(gui::Window& w, Game& g, const char* name) {
    if (!editor().recipe) return;                           // it was deleted while the user typed
    const List& recipes = own_company(g).recipes();
    Recipe* const shown = g.shown_recipe().get();
    for (int32_t i = 0; i < recipes.count; ++i) if (auto* const r = recipes.at<Recipe>(i); r != shown && has_name(*r, name)) {
        show_message(g, kAskRecipeName, texts()[text_id::kCreateRecipes], texts()[text_id::kChooseOtherRecipeName], nullptr);
        return;
    }
    std::strcpy(editor().recipe->name(), name);
    if (shown) std::strcpy(shown->name(), name);
    w.set_text(kTitle, name);
    g.main_window()->notify(kNameHasChanged, gui::Note::Answer, 1);
}
void clear_pizza(gui::Window& w, Game& g) {
    Recipe& recipe = *editor().recipe;
    remove_toppings(*g.main_window());
    recipe.clear_toppings();
    recipe.is_changed() = 1;
    rate(g, recipe);
    w.show(kSave, true);
    editor().placed = 0;
    show_recipe_moods(w, kMood, &recipe);
}
} // namespace create
} // namespace
void fill_create_recipe(gui::Window& w, bool is_new) {
    using namespace create;
    IngredientShelf& s = editor();
    s.held = kNotHeld;
    branch_views().new_recipe_is_empty = 0;
    branch_views().holds_ingredient = 0;
    branch_ports().at_end(w, PageEnd::CreateRecipe);
    window_ports().menu().tells_moves = 1;
    prepare(w, s, is_new);
    prepare_pieces(w);
    w.hide_now(kSave);
    if (Recipe* const recipe = s.recipe.get()) {
        w.set_text(kTitle, recipe->name());
        s.placed = recipe->visible_toppings();
        if (recipe->is_changed() == 1) w.show(kSave, true);
    } else {
        w.set_text(kTitle, texts()[text_id::kCreateRecipes]);
        s.placed = 0;
    }
    fill(w, s);
    w.set_button_text(kRename, texts()[text_id::kChangeRecipeName]);
    show_recipe_moods(w, kMood, game().shown_recipe().get());
}
void end_create_recipe() {
    if (editor().recipe) editor().recipe->sum_up();
    window_ports().menu().drop_cursor();
    window_ports().menu().tells_moves = 0;
    shelf::clear(editor());
}
void on_create_recipe_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace create;
    Game& g = game();
    IngredientShelf& s = editor();
    if (note == gui::Note::Button) leave_dialog(g);
    if (on_event(w, s, id, note, value)) return;
    if (note == gui::Note::Button) switch (id) {
    case kRename: drop(s); ask_for_name(g); break;
    case create::kSave: create::save(w, g); break;
    case kNew: if (branch_views().new_recipe_is_empty != 1) start_new_recipe(w, g); break;
    case kHelp: show_help(g, kHelpWasRead, "re_rezepte.txt", texts()[text_id::kCreateRecipes], nullptr); break;
    default: break;
    } else if (note == gui::Note::Answer) switch (id) {
    case kSaveRecipe:
        if (!save_recipe(*s.recipe)) return tell(g, text_id::kAttention, text_id::kRecipeNotSaved);
        tell(g, text_id::kRecipeInformation, text_id::kRecipeWasSaved);
        drop(s);
        if (tutorial_waits_at(g, kNeedsRecipe)) finish_tutorial_step(g);
        branch_views().new_recipe_is_empty = 0;
        break;
    case kRecipeNamed: create::rename(w, g, gui::pointer<const char>(value)); break;
    case kShowRecipe: fill_create_recipe(w, false); break;
    case kPlaceIngredient:
        if (!branch_views().holds_ingredient) break;
        window_ports().sound().play(kIngredientFalls);
        branch_ports().drop_ingredient(false, *gui::pointer<const Point>(value));
        w.show(create::kSave, true);
        break;
    case kClearPizza: clear_pizza(w, g); break;
    case kTakeBackTopping: if (take_back(s)) w.show(create::kSave, true); break;
    case kRepeatTopping: if (repeat(s)) w.show(create::kSave, true); break;
    case kAskRecipeName: ask_for_name(g); break;
    case kClickNewRecipe: start_new_recipe(w, g); break;
    default: break;
    }
}
void save_create_recipe_view(Writer& to) { to.put(editor().kind); }
void load_create_recipe_view(Reader& from) { from.get(editor().kind); }

// ---- the recipe for the contest --------------------------------------------------------------------------------------------------
namespace {
void show_contest_moods(gui::Window& w, Game& g) {
    Recipe* const recipe = contest_editor().recipe.get();
    if (recipe) recipe->rate(g.own_player_company());
    show_recipe_moods(w, shelf::kMood, recipe);
}
} // namespace
void fill_create_contest_recipe(gui::Window& w) {
    using namespace shelf;
    Game& g = game();
    IngredientShelf& s = contest_editor();
    s.held = kNotHeld;
    branch_views().holds_ingredient = 0;
    window_ports().menu().tells_moves = 1;
    w.remove_groups();
    prepare(w, s, true);
    branch_ports().at_end(w, PageEnd::CreateContestRecipe);
    s.recipe = own_company(g).contest_recipe();
    if (g.shown_recipe() != s.recipe) g.main_window()->notify(kShowContestRecipe, gui::Note::Answer, address_of(s.recipe.get()));
    prepare_pieces(w);
    w.set_text(kTitle, s.recipe ? s.recipe->name() : texts()[text_id::kCreateRecipes]);
    s.placed = s.recipe ? s.recipe->visible_toppings() : 0;
    fill(w, s);
    show_contest_moods(w, g);
}
void end_create_contest_recipe() {
    window_ports().menu().drop_cursor();
    window_ports().menu().tells_moves = 0;
    if (gui::Window* const pizza = game().main_window().get()) remove_toppings(*pizza);
    shelf::clear(contest_editor());
}
void on_create_contest_recipe_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    enum { kFinish = 8002 };
    Game& g = game();
    IngredientShelf& s = contest_editor();
    if (note == gui::Note::Button) leave_dialog(g);
    if (shelf::on_event(w, s, id, note, value)) return;
    if (note == gui::Note::Button) {
        if (id == kHelp) show_help(g, kHelpWasRead, "re_wettbewerb_rezepte.txt", texts()[text_id::kCreateRecipes], nullptr);
        else if (id == kFinish) {
            own_company(g).contest_entry() = -1;
            if (gui::Window* const pizza = g.main_window().get()) pizza->notify(kContestIsOver, gui::Note::Answer);
        }
    } else if (note == gui::Note::Answer) switch (id) {
    case kShowRecipe: fill_create_recipe(w, false); break;  // looks wrong: this is the other page
    case kPlaceIngredient:
        if (!branch_views().holds_ingredient) break;
        window_ports().sound().play(kIngredientFalls);
        branch_ports().drop_ingredient(true, *gui::pointer<const Point>(value));
        break;
    case kClearPizza:
        remove_toppings(*g.main_window());
        s.recipe->clear_toppings();
        s.recipe->is_changed() = 1;
        s.placed = 0;
        show_contest_moods(w, g);
        break;
    case kTakeBackTopping: shelf::take_back(s); break;
    case kRepeatTopping: shelf::repeat(s); break;
    default: break;
    }
}

// ---- the window with the pizza ------------------------------------------------------------------------------------------------------
namespace {
namespace pizza {
enum { kLast = 1013, kNext, kCity = 1018, kRestaurant, kRecipes, kStatistics, kRivals, kList = 1036, kName = 1039, kFirstFilm = 1041, kLastFilm = 1045,
       kClear = 1070, kRedo, kUndo, kClock = 1076, kTime, kClockName = 1079, kChopper, kBin = 1083, kFirstLetter = 7000, kLastLetter = 7010, kMoney = 8002,
       kLogo = 8006, kUnused = 8007 };
constexpr int32_t kUnusedCount = 95;
constexpr int32_t kLeftKey = 0x131, kRightKey = 0x133;

auto& state() { return branch_views().pizza; }
int32_t page(Game& g) { return g.page_number(g.view()); }
bool is_contest(int32_t page) { return page >= kFirstContestPage && page <= kLastContestPage; }
bool lists_recipes(Game& g) { return page(g) != kSelectedPage && !is_contest(page(g)); }
void draw_topping(gui::Window& w, Topping& topping, int32_t position) {
    char file[64];
    picture_of(file, topping.ingredient() + 1, topping.cut());
    add_topping(w, position, topping.left(), topping.top(), file, topping.direction());
}
// null: a new one, that is not in any list.
void edit(gui::Window& w, Recipe* recipe) {
    Ptr<Recipe>& edited = editor().recipe;
    if (edited) {
        rate(game(), *edited);
        remove_toppings(w);
    }
    edited = recipe ? recipe : new_recipe(nullptr, 0);
    const List& toppings = edited->toppings();
    for (int32_t i = 0; i < toppings.count; ++i) if (auto& t = *toppings.at<Topping>(i); !t.removed()) draw_topping(w, t, i);
    if (toppings.count > 0) w.changed_all = 1;
}
// The pizzas of the others become ready with the contest.
void show_contest_pizza(gui::Window& w, Game& g, Recipe& recipe) {
    City& city = g.played_city();
    int32_t percent = city.contest_duration() ? 100 - city.contest_hours() * 100 / city.contest_duration() : 100;
    if (own_company(g).contest_recipe().get() == &recipe) percent = 100;
    remove_toppings(w);
    for (int32_t i = 0, n = recipe.toppings().count * percent / 100; i < n; ++i) if (auto& t = *recipe.toppings().at<Topping>(i); !t.removed())
        draw_topping(w, t, i);
    w.changed_all = 1;
}
void show_name(gui::Window& w, Recipe* recipe) { w.set_text(kName, recipe ? recipe->name() : texts()[text_id::kNoRecipes]); }
Recipe* recipe_at_position() { return state().company->recipes().at<Recipe>(state().position); }
void show_position(gui::Window& w, Game& g) {
    Recipe* const recipe = recipe_at_position();
    edit(w, recipe);
    show_name(w, recipe);
    g.shown_recipe() = recipe;
    if (gui::Window* const page = g.page().get()) page->notify(kShowRecipe, gui::Note::Answer, 1);
}
void show_time_left(gui::Window& w, Game& g) { print(w, kTime, "%d %s", g.played_city().contest_hours(), texts()[text_id::kHourSign]); }
void go_on(gui::Window& w, Game& g, int32_t by) {
    const int32_t count = state().company->recipes().count;
    if (count <= 0) return;
    w.press(kRecipes, true);
    int32_t& position = state().position;
    position += by;
    if (position < 0) position = count - 1;
    else if (position >= count) position = 0;
    show_position(w, g);
}
void choose_recipe(gui::Window& w, Game& g) {
    const List& recipes = state().company->recipes();
    if (recipes.count <= 0) return;
    w.press(kRecipes, true);
    List& choices = *new_choices();
    for (int32_t i = 0; i < recipes.count; ++i) add_choice(choices, recipes.at<Recipe>(i)->name(), uint32_t(i));
    choose_town(g, kEditedRecipeChosen, texts()[text_id::kChoiceOfRecipes], texts()[text_id::kChooseRecipe], &choices, state().position, &w);
}
// The machine that cuts the ingredient on the mouse opens and shuts.
void move_chopper(gui::Window& w, bool opens) {
    constexpr int32_t kAnimation = 1, kOpens = 13;          // the last one is a sound
    w.tell(kChopper, gui::Kind::Picture, gui::Message::StopAnimation);
    int32_t& number = *gui::pointer<int32_t>(gui::ports().share(int32_t(kChopper)));
    auto* const chopper = gui::pointer<AnimationSet>(w.tell(kChopper, gui::Kind::Picture, gui::Message::GetContent, 0, address_of(&number)));
    if (!chopper) return;
    Segment& run = chopper->sequences()[kAnimation].segments[0];
    run.first = int16_t(chopper->frame(number));            // from where it is now
    run.last = opens ? int16_t(chopper->frame_count() - 1) : int16_t(0);
    if (opens) window_ports().sound().play(kOpens);
    w.tell(kChopper, gui::Kind::Picture, gui::Message::StartAnimation, kAnimation);
}
void tell_page(Game& g, int32_t news) { if (gui::Window* const page = g.page().get()) page->notify(news, gui::Note::Answer, 1); }
void leave(Game& g, Game::View to) {
    shelf::drop(editor());
    if (page(g) == kSelectedPage) {                         // the page that was there before comes back next time
        const int32_t before = g.last_page_number(g.view());
        g.last_page_number(Game::PizzaView) = g.page_number(Game::PizzaView);
        g.page_number(Game::PizzaView) = before;
    }
    if (to == Game::RestaurantView) show_own_restaurant(g);
    g.person_was_chosen() = 0;
    g.shown_person() = nullptr;
    change_view(g, to, 0);
}
void ask_to_clear(gui::Window& w, Game& g) {
    w.press(kRecipes, true);
    if (page(g) == kRecipePage) {
        rate(g, *editor().recipe);
        if (editor().recipe->toppings().count < 1) return;
    }
    ask(g, kClearPizza, texts()[text_id::kCreateRecipes], texts()[text_id::kReallyRemoveToppings], kNoAnswer, nullptr, -1, false);
}
void end_contest(gui::Window& w, Game& g) {
    constexpr int32_t kFirstPage = 1;
    close_page(g);
    g.last_page_number(Game::PizzaView) = g.page_number(Game::PizzaView);
    g.page_number(Game::PizzaView) = kFirstPage;
    const uint32_t number = open_recipe_page(g);
    mark_recipe_tabs(*g.tabs());
    window_ports().menu().show(int32_t(number));
    for (const int32_t id : {int32_t(kClock), int32_t(kTime), int32_t(kClockName)}) w.hide_now(id);
}
void on_button(gui::Window& w, Game& g, int32_t id) {
    leave_dialog(g);
    switch (id) {
    case kLast: case kNext: case kList:
        if (!lists_recipes(g)) break;
        shelf::drop(editor());
        if (id == kList) choose_recipe(w, g);
        else go_on(w, g, id == kLast ? -1 : 1);
        break;
    case kCity: leave(g, Game::CityView); break;
    case kRestaurant: leave(g, Game::RestaurantView); break;
    case kStatistics: leave(g, Game::StatisticsView); break;
    case kRivals: leave(g, Game::SystemView); break;
    case kClear: ask_to_clear(w, g); break;
    case kRedo: w.press(kRecipes, true); tell_page(g, kRepeatTopping); break;
    case kUndo: w.press(kRecipes, true); tell_page(g, kTakeBackTopping); break;
    case kBin: tell_page(g, kDropIngredient); break;
    default: break;
    }
}
void on_answer(gui::Window& w, Game& g, int32_t id, uint32_t value) {
    auto& s = state();
    switch (id) {
    case kRestaurantsHaveChanged: w.show(kRestaurant, own_company(g).restaurants_in(g.current_city()) != 0); break;
    case kEditedRecipeChosen: s.position = g.dialog_position(); show_position(w, g); break;
    case kShowRecipe: {
        if (int32_t(value) >= 0) s.position = int32_t(value);
        else if (s.position >= s.company->recipes().count) s.position = 0;
        Recipe* const recipe = recipe_at_position();
        g.shown_recipe() = recipe;
        edit(w, recipe);
        show_name(w, recipe);
        break;
    }
    case kShowContestRecipe: {
        auto* const recipe = gui::pointer<Recipe>(value);
        g.shown_recipe() = recipe;
        show_contest_pizza(w, g, *recipe);
        show_name(w, recipe);
        break;
    }
    case kNameHasChanged: show_name(w, g.shown_recipe().get()); break;
    case kClickCity: change_view(g, Game::CityView, 0); break;
    case kClickRestaurant: show_own_restaurant(g); change_view(g, Game::RestaurantView, 0); break;
    case kClickStatistics: change_view(g, Game::StatisticsView, 0); break;
    case kClickRivals: change_view(g, Game::SystemView, 0); break;
    case kClickRecipes: w.press(kRecipes, true); break;
    case kClickPreviousRecipe: go_on(w, g, -1); break;
    case kClickNextRecipe: go_on(w, g, 1); break;
    case kClickRecipeList: choose_recipe(w, g); break;
    case kHourHasPassed: if (g.played_city().contest_hours()) show_time_left(w, g); break;
    case kRecipeTabsHaveChanged: mark_recipe_tabs(*g.tabs()); break;
    case kContestIsOver: end_contest(w, g); break;
    default: break;
    }
}
} // namespace pizza
} // namespace
void fill_pizza_editor(gui::Window& w) {
    using namespace pizza;
    Game& g = game();
    auto& s = pizza::state();
    for (int32_t id = kFirstFilm; id <= kLastFilm; ++id) w.set_feels_mouse(id, false);
    branch_ports().at_end(w, PageEnd::PizzaEditor);
    w.add_hotkey(kLast, kLeftKey);
    w.add_hotkey(kNext, kRightKey);
    Company& company = own_company(g);
    if (!company.restaurants_in(g.current_city())) {
        w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 4>{kRecipes, kCity, kStatistics, kRivals});
        w.press(kRestaurant, false);
        w.show(kRestaurant, false);
    } else {
        w.add_group(gui::Group::Kind::OneDown, std::array<int32_t, 5>{kRecipes, kRestaurant, kCity, kStatistics, kRivals});
        if (!g.shown_restaurant() && company.restaurants().count) {
            g.shown_restaurant() = company.restaurants().at<Restaurant>(0);
            window_ports().sound().choose_music();
        }
    }
    show_time(g, &w);
    show_logo(w, kLogo, &company);
    s.company = &company;
    Recipe* recipe = g.shown_recipe().get();
    if (is_contest(page(g))) recipe = company.contest_recipe().get();
    else if (page(g) != kSelectedPage) {
        if (recipe) s.position = company.position_of_recipe(recipe);
        else recipe = recipe_at_position();
    }
    edit(w, recipe);
    if (recipe) g.shown_recipe() = recipe;
    show_name(w, recipe);
    const bool in_contest = has_rival_in_contest(g) && company.contest_entry() != -1;
    for (const int32_t id : {int32_t(kClock), int32_t(kTime), int32_t(kClockName)}) {
        if (in_contest) w.show(id, true);
        else w.hide_now(id);
    }
    if (in_contest) show_time_left(w, g);
    g.money_display()->open(address_of(&w), kMoney);
    g.money_display()->set(int64_t(company.money()), false);
    w.set_help(kBin, true, nullptr);
    if (!g.player(0)->tasks()->is_over()) show_tutorial(g, true);
    hide_all(w, kUnused, kUnusedCount);
}
void end_pizza_editor() {
    game().money_display()->close();
    if (editor().recipe) rate(game(), *editor().recipe);
}
void on_pizza_editor_event(gui::Window& w, int32_t id, gui::Note note, uint32_t value) {
    using namespace pizza;
    constexpr int32_t kChops = 0, kPutsTogether = 11, kBinOpens = 14;   // sounds
    Game& g = game();
    if (id >= kFirstLetter && id <= kLastLetter) {
        open_letter(g, int32_t(note), id);
        return;
    }
    Sound& sound = window_ports().sound();
    switch (note) {
    case gui::Note::Button: on_button(w, g, id); break;
    case gui::Note::Hover:
        if (id == kChopper && branch_views().holds_ingredient) move_chopper(w, true);
        else if (id == kBin && g.player(0)->tasks()->tutorial_step() >= Player::Tasks::kTutorialEnd) sound.play(kBinOpens);
        break;
    case gui::Note::HoverLeave: if (id == kChopper && branch_views().holds_ingredient) move_chopper(w, false); break;
    case gui::Note::Static:
        if (id != kChopper) break;
        tell_page(g, kCutFiner);
        sound.play(kChops);
        break;
    case gui::Note::StaticRightClick:
        if (id != kChopper) break;
        pizza::state().right_click_is_free = 0;
        tell_page(g, kCutCoarser);
        sound.play(kPutsTogether);
        break;
    case gui::Note::WindowHide:
        g.messages().hide(false);
        close_tutorial(g);
        window_ports().menu().tells_moves = 0;
        break;
    case gui::Note::WindowShow:
        g.messages().show(address_of(&w), kFirstLetter);
        window_ports().menu().tells_moves = 1;
        break;
    case gui::Note::Answer: on_answer(w, g, id, value); break;
    default: break;
    }
}
} // namespace pc2::sim
