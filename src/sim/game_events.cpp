// What the game itself does when the window system or a part of the game tells it something, and the small map.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <limits>
#include <strings.h>
#include "sim/animation.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/drawing_ports.h"
#include "sim/furniture.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_cursor.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_view.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/picture.h"
#include "sim/placing.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/sprite.h"
#include "sim/text_numbers.h"
#include "sim/texts.h"
#include "sim/view_pages_town.h"
#include "sim/view_saves.h"

namespace pc2::sim {
namespace {
using gui::Note;
constexpr gui::Note kGameNote = Note(int32_t(Note::User) + 1);      // the game tells one of its windows something
constexpr int32_t kIngredientPlaced = -0x1866c;                     // such a message; value: address of the place
constexpr int32_t kPizzaPage = 2, kPizzaContestPage = 7, kFurniturePage = 3;    // of their views
constexpr int32_t kPlacingWarehouseFurniture = 11;                  // Game::page_state()
constexpr int32_t kSpace = 16, kPause = 1695, kTimeIsUp = 1649, kAimMissed = 1702, kBankrupt = 146;     // phrases

GameStartPorts& ports() { return game_start_ports(); }
Sound& sound() { return *program().sound; }
Game* running_game() { return ports().game_slot().get(); }
bool is_town_view(int32_t v) { return v >= Game::CityView && v <= Game::OfficeView; }

// ---- buildings -----------------------------------------------------------------------------------------------------------
void open_in_town(Game& g, Building& b) {
    g.shown_building() = nullptr;                                   // so that its page is opened again
    show_building_page(b, false);
    g.shown_building() = &b;
    b.show();
}
void show_in_city(Game& g, Building& b) {
    g.shown_building() = &b;
    b.show();
    change_view(g, Game::CityView, 1);
}
void show_restaurant(Game& g, Restaurant* r) {
    g.shown_restaurant() = r;
    sound().choose_music();
    g.last_page_number(Game::RestaurantView) = g.page_number(Game::RestaurantView);
    g.page_number(Game::RestaurantView) = 1;
    change_view(g, Game::RestaurantView, 0);
}
void show_own_restaurant_in_town(Game& g) {
    if (!is_town_view(g.view())) return;
    Restaurant* r = g.shown_restaurant().get();
    if (!r) r = g.company(g.own_company())->restaurants().at<Restaurant>(0);
    if (r && r->building()) open_in_town(g, *r->building());
}

// ---- keys ----------------------------------------------------------------------------------------------------------------
namespace key {
// with Ctrl: letters from 1
constexpr int32_t kBuildings = 0x02, kFindPerson = 0x06, kRivals = 0x0b, kGoals = 0x0d, kScreenshot = 0x10, kOptions = 0x11, kSpace = ' ',
    kLeft = 0x131, kRight = 0x133, kF1 = 0x139, kF2 = 0x13a, kF3 = 0x13b, kF4 = 0x13c, kF5 = 0x13d, kF7 = 0x13f, kF9 = 0x141, kPause = 0x191;
}
// The secret word of the authors. A wrong key in between does no harm.
bool is_next_of_secret_word(int32_t pressed) {
    constexpr uint8_t kWord[] = {0x13, 0x14, 0x0f, 0x0c, 0x10};     // Ctrl with S, T, O, L, P
    int32_t& at = ports().cheat_position();
    if (pressed != kWord[at]) return false;
    if (++at == int32_t(std::size(kWord))) {
        ports().has_cheats() = 1;
        at = 0;
    }
    return true;
}
void save_screenshot() {
    gui::MenuSystem& menu = *program().menu;
    Picture* const p = new_picture(menu.width, menu.height, 2);
    menu.take_screen(*p);
    static int32_t number = 0;
    char file[32];
    do std::snprintf(file, sizeof file, "pizza_shot%d.tga", number++); while (ports().file_exists(file));
    ports().save_picture(*p, file);
    ports().beep();
    ports().destroy(p);
}
void offer_mission(Game& g) {
    Missions& m = *g.player(0)->missions();
    if (m.offered()) return;
    m.offer(Missions::kChoose, Missions::kChoose, Mission::None, Missions::kChoose, Missions::kChoose, Reward::None, Punishment::None);
    m.letter() = g.messages().tell(statement::kNewMission, MessageKind::Mission, -1, -1, nullptr, true, texts()[text_id::kNewMission], texts()[kSpace]);
    m.offered() = 1;
}
void press_key(Game& g, int32_t pressed) {
    constexpr int32_t kViews = 8;                                   // those after them are the results of a day, which have to be left in their own way
    const bool cheats = ports().has_cheats() != 0;
    const auto go_to = [&](int32_t view) { if (g.view() < kViews && g.view() != view) change_view(g, view, 0); };
    switch (pressed) {
    case key::kBuildings: choose_place(g); break;
    case key::kFindPerson: ask_for_person(g); break;
    case key::kRivals: if (cheats) show_player_status(g); break;
    case key::kGoals: if (cheats) g.player(0)->tasks()->check(0, true); break;
    case key::kOptions: save_again(); break;
    case key::kSpace: if (g.view() == Game::RestaurantView && g.page_number(Game::RestaurantView) == kFurniturePage) stop_placing(g, true); break;
    case 'g': if (cheats) g.player(0)->missions()->check(Mission::None, -1, 0); break;
    case 'm': if (cheats) offer_mission(g); break;
    case key::kLeft: case key::kRight: show_own_restaurant_in_town(g); break;
    case key::kF1: go_to(Game::CityView); break;
    case key::kF2: if (g.company(g.own_company())->restaurants().live > 0) go_to(Game::RestaurantView); break;
    case key::kF3: go_to(Game::PizzaView); break;
    case key::kF4: go_to(Game::StatisticsView); break;
    case key::kF5: go_to(Game::SystemView); break;
    case key::kF9: if (cheats) g.clock().step_ms = g.clock().step_ms == kClockStep ? kFastClockStep : kClockStep; break;
    case key::kPause:
        if (!cheats) {
            if (g.paused()) break;
            g.pause();
            program().game_is_left = int32_t(GameEnd::Pause);
            show_failure_in_menu(texts()[kSpace], texts()[kPause]);
        } else if (g.paused()) g.resume();
        else g.pause();
        break;
    default: break;
    }
}
void key_pressed(gui::Window* window, int32_t pressed) {
    Game* const g = running_game();
    if (g && g->dialog()) {
        window = g->dialog().get();
        if (ports().ask_about_key(*window, pressed)) return;
    }
    if (is_next_of_secret_word(pressed)) return;
    if (window && ports().ask_about_key(*window, pressed)) return;  // a dialog for the second time
    if (ports().end_film(window, pressed)) return;
    if (pressed == key::kScreenshot) save_screenshot();
    if (pressed == key::kF7 && ports().has_cheats()) sound().turn(!sound().on());
    if (Game* const still = running_game()) press_key(*still, pressed);
}

// ---- furniture and ingredients that hang on the mouse ------------------------------------------------------------------------
bool places_furniture(Game& g) {
    return g.view() == Game::RestaurantView && (g.page_number(Game::RestaurantView) == kFurniturePage || g.page_state() == kPlacingWarehouseFurniture);
}
void place_furniture(Game& g, Point mouse) {
    const Point cell{g.placed_column(), g.placed_row()};
    if (!ports().can_place(g, cell.x, cell.y, true, true, mouse.x, mouse.y)) return;
    auto& f = *static_cast<Furniture*>(host().allocate(Furniture::kBytes));
    f.vtable() = host().vtable(Class::Furniture);
    f.create(g.placed_type(), g.placed_variant());
    Map& map = *g.shown_map();
    Restaurant& r = *g.shown_restaurant();
    if (g.page_state() != kPlacingWarehouseFurniture) {             // that has been paid for
        constexpr int kFurnishing = 4;
        r.spend(kFurnishing, float(f.price(*g.company(g.own_company())->leader())), false, -1);
    }
    r.add_furniture(&f, cell.x, cell.y);
    map.put_sprite(*map.cell(cell.x, cell.y), map.ghost_sprite(), 1);
    map.mark_furniture(r);
    take_away(g, r, f);                                             // from the way of the figures
    if (g.page_state() != kPlacingWarehouseFurniture) return;
    g.placed_type() = -1;                                           // there was only one
    map.is_placing() = 0;
    g.shown_furniture() = &f;
}
void move_furniture(Game& g, Point mouse) {
    {
        const Locked figures(g.figures_lock());
        if (ports().can_place(g, mouse.x, mouse.y, false, false, -1, -1)) {
            Map& map = *g.shown_map();
            const int32_t cell = map.cell_at(mouse.x, mouse.y, Map::From::View)->state->number;
            g.placed_column() = cell % map.columns();
            g.placed_row() = cell / map.columns();
        }
    }
    ports().wake_up();
}
// Over the dough an ingredient is shown as it is, elsewhere it is checkered.
bool show_whether_it_fits(Game& g, uint32_t direction, bool checkered) {
    gui::MenuSystem& menu = *program().menu;
    const bool fits = ports().lies_on_dough(g, *menu.cursor_sprite, {menu.cursor->x, menu.cursor->y});
    if (fits == checkered) menu.cursor->turn(direction, !fits);
    return fits;
}
void move_ingredient(Game& g, Point mouse) {
    constexpr int32_t kEditorX = 580, kEditorY = 180, kPizzaEnd = 595;
    gui::MenuSystem& menu = *program().menu;
    const int32_t shift = ports().extra_width();
    if (menu.cursor_sprite) show_or_hide_tutorial(g, mouse.x >= kEditorX + shift || mouse.y >= kEditorY);
    if (menu.cursor_sprite && g.view() == Game::PizzaView)
        ports().ingredient_fits() = show_whether_it_fits(g, menu.cursor->turned(), menu.cursor->is_checkered != 0);
    // Beside the pizza the mouse is an arrow, for the buttons.
    if (ports().shows_ingredient() == 1) {
        if (mouse.x <= kPizzaEnd + shift) return;
        menu.show_cursor(false, gui::Cursor::kKeep, gui::Cursor::kKeep);
        ports().shows_ingredient() = 0;
    } else if (mouse.x < kPizzaEnd + shift && !ports().hides_ingredient()) {
        menu.show_cursor(true, gui::Cursor::kKeep, gui::Cursor::kKeep);
        ports().shows_ingredient() = 1;
    }
}
void turn_ingredient(Game& g) {
    if (g.view() != Game::PizzaView) return;
    if (ports().turns_ingredient() != 1) {
        ports().turns_ingredient() = 1;
        return;
    }
    gui::MenuSystem& menu = *program().menu;
    if (!menu.cursor_sprite) return;
    const uint32_t direction = (menu.cursor->turned() + 1) & 7;
    const bool checkered = menu.cursor->is_checkered != 0;
    menu.cursor->turn(direction, checkered);
    show_whether_it_fits(g, direction, checkered);
}
void mouse_moved(Game& g, Point mouse) {
    if (g.view() == Game::PizzaView) move_ingredient(g, mouse);
    else if (places_furniture(g)) move_furniture(g, mouse);
}
void mouse_pressed(Game& g, uint32_t place) {
    const int32_t page = g.page_number(Game::PizzaView);
    if (g.view() == Game::PizzaView && (page == kPizzaPage || page == kPizzaContestPage) && g.page() && ports().ingredient_fits())
        g.page()->notify(kIngredientPlaced, kGameNote, place);
    if (!places_furniture(g)) return;
    if (g.ignores_click()) g.ignores_click() = 0;
    else place_furniture(g, *from_address<Point>(place));
}

// ---- news of the game ------------------------------------------------------------------------------------------------------
void tell_end(Game& g, int32_t text, int32_t title, int32_t statement) {    // both: numbers of phrases
    show_failure(g, texts()[text], texts()[title]);
    sound().play_statement(statement);
}
// One of the animations beside the city moves now and then.
void play_decoration(Game* g) {
    constexpr int32_t kDecorations[] = {0x415, 0x414, 0x413, 0x412, 0x411}, kPercentWithout = 75;
    if (int32_t(random().in_range(0, 100)) <= kPercentWithout || !g || !g->main_window()) return;
    gui::Window& w = *g->main_window();
    const int32_t id = kDecorations[random().below(std::size(kDecorations))];
    if (w.find(id)) w.tell(id, gui::Kind::Picture, gui::Message::StartAnimation, 1);
}
bool tell(Game& g, GameNote note, uint32_t value) {
    switch (note) {
    case GameNote::TimeIsUp: tell_end(g, kSpace, g.player(0)->tasks()->hours_left() ? kAimMissed : kTimeIsUp, statement::kTimeIsUp); break;
    case GameNote::Bankrupt: tell_end(g, kBankrupt, kSpace, statement::kCompanyLost); break;
    case GameNote::BuildingChosen:
        if (Building* const b = g.found_building().get()) is_town_view(g.view()) ? open_in_town(g, *b) : show_in_city(g, *b);
        break;
    case GameNote::MinutePassed: save_from_time_to_time(g); break;
    case GameNote::HourPassed: g.end_hour(); break;
    case GameNote::NameEntered: search_person(g, from_address<char>(value)); break;
    case GameNote::PersonChosen: show_chosen_person(g); break;
    case GameNote::CompanyChosen: become_company(g, -1); break;
    case GameNote::GoOn: g.resume(); break;
    case GameNote::ShowRestaurant: change_view(g, Game::RestaurantView, 1); break;
    case GameNote::ShowCity: change_view(g, Game::CityView, 1); break;
    default: return false;
    }
    return true;
}
} // namespace

static bool g_ignores_events = false;                               // only the thread of the main loop uses it
void ignore_game_events(bool ignored) { g_ignores_events = ignored; }

void game_event(gui::Window* window, int32_t, Note note, uint32_t value) {
    if (g_ignores_events && note != Note::Shutdown) return;
    Game* const g = running_game();
    switch (note) {
    case Note::Key: return key_pressed(window, int32_t(value));
    case Note::LeftButtonDown: if (g) mouse_pressed(*g, value); return;
    case Note::MouseMove: if (g) mouse_moved(*g, *from_address<Point>(value)); return;
    case Note::RightButtonUp: if (g) turn_ingredient(*g); return;
    case Note::Shutdown: return gui::ports().end_program();
    case Note::WindowUpdate: if (!program().is_busy) sound().choose_music(); return;
    default: break;
    }
    if (GameNote(note) == GameNote::QuarterPassed) return play_decoration(g);
    if (g) tell(*g, GameNote(note), value);
    if (GameNote(note) == GameNote::HourPassed) sound().advise();
}

// ---- the small map -----------------------------------------------------------------------------------------------------------
namespace {
Building* building_with_sign(Game& g, int32_t id) {
    List& all = g.played_city().buildings();
    for (int32_t i = 0; i < all.live; ++i) if (auto* const b = all.at<Building>(i); b && b->door() == id) return b;
    return nullptr;
}
// The sign of a restaurant that is nearest to the mouse; -1: there is none.
int32_t nearest_restaurant_sign(Game& g, gui::Window& w, Point mouse) {
    constexpr int32_t kLastOfRestaurants = 7;                       // pictures with the signs
    int32_t nearest = -1, smallest = std::numeric_limits<int32_t>::max();
    for (int32_t i = 0; i < w.count; ++i) {
        int32_t id;
        const gui::Element* const e = w.at(i, id);
        if (id == kMapElement) continue;
        const uint32_t animation = gui::ports().share(int32_t{0});
        w.tell(id, gui::Kind::Picture, gui::Message::GetContent, 0, animation);
        if (g.building_symbols()->frame(*from_address<int32_t>(animation)) > kLastOfRestaurants) continue;
        const int32_t dx = mouse.x - e->x, dy = mouse.y - e->y, distance = dx * dx + dy * dy;
        if (distance >= smallest) continue;
        nearest = e->id;
        smallest = distance;
    }
    return nearest;
}
void click_sign(Game& g, int32_t id) {
    List& all = g.played_city().buildings();
    for (int32_t i = 0, count = all.live; i < count; ++i) {
        auto* const b = all.at<Building>(i);
        if (!b || b->door() != id) continue;
        g.shown_person() = nullptr;
        g.person_was_chosen() = 1;
        if (is_town_view(g.view())) open_in_town(g, *b);
        else if (g.view() != Game::RestaurantView) show_in_city(g, *b);
        else {
            if (b->premises() != -1 && b->type() == BuildingType::Restaurant) return show_restaurant(g, g.restaurant(b->company(), b->premises()));
            g.shown_building() = b;
            b->show();
            const bool own_headquarters = b->type() == BuildingType::Headquarters && b->company() == g.own_player_company();
            return change_view(g, own_headquarters ? Game::HeadquartersView : b->type() == BuildingType::Administration ? Game::OfficeView : Game::CityView, 1);
        }
    }
}
void go_to_place(Game& g, gui::Window& w, Point mouse) {
    constexpr int32_t kSize = 128;                                  // of the small map
    Map& map = *g.played_city().map();
    const Size view = drawing_ports().view_size();
    w.to_inside(mouse);
    const auto place = [](int32_t at, int32_t first, int32_t last, int32_t shown) { return (last + shown - first) * at / kSize - (shown >> 1) + first; };
    const int32_t y = place(mouse.y, map.view_min_y(), map.view_max_y(), view.height);
    move_view(g, map, place(mouse.x, map.view_min_x(), map.view_max_x(), view.width), y);
}
void press_map(Game& g, gui::Window& w, uint32_t place) {
    g.shown_person() = nullptr;
    g.person_was_chosen() = 1;
    if (g.view() == Game::RestaurantView) {                        // to the restaurant that is nearest
        Point& mouse = *from_address<Point>(place);
        w.to_inside(mouse);
        const int32_t sign = nearest_restaurant_sign(g, w, mouse);
        Building* const b = sign == -1 ? nullptr : building_with_sign(g, sign);
        if (!b || b->premises() == -1) return;
        return show_restaurant(g, g.restaurant(b->company(), b->premises()));
    }
    g.drag() = Game::Drag::SmallMap;
    if (g.view() >= Game::PizzaView && g.view() <= Game::SystemView) change_view(g, Game::CityView, 0);
    let_signs_feel(g, false);
    go_to_place(g, w, *from_address<Point>(place));
}
} // namespace

void let_signs_feel(Game& g, bool feel_mouse) {
    gui::Window* const w = program().menu->find(g.small_map_number());
    if (!w) return;
    for (int32_t i = 0; i < w->count; ++i) {
        int32_t id;
        gui::Element* const e = w->at(i, id);
        if (id != kMapElement) e->feels_mouse = feel_mouse;
    }
}
void small_map_event(Game& g, gui::Window& w, int32_t id, Note note, uint32_t value) {
    switch (note) {
    case Note::Static: return click_sign(g, id);
    case Note::GraphicLeftPress: case Note::GraphicRightPress: return press_map(g, w, value);
    case Note::GraphicMove: if (g.drag() == Game::Drag::SmallMap) go_to_place(g, w, *from_address<Point>(value)); return;
    case Note::GraphicLeftRelease: case Note::GraphicRightRelease:
        g.drag() = Game::Drag::None;
        return let_signs_feel(g, true);
    default: return;
    }
}

// ---- sounds of buttons ---------------------------------------------------------------------------------------------------------
void play_element_sound(gui::Window* window, int32_t id, gui::Kind kind, uint32_t moment) {
    enum Moment : uint32_t { Pressed = 0, AtItsEnd = 2 };           // the second one: of a slider or a list
    enum Sound : int32_t { kFirstKind = 1, kClear = 7, kUndo = 8, kTrash = 10, kTakeIngredient = 12, kArrow = 15, kButton = 16, kSideBar = 17, kTextField = 18,
        kSlider = 21 };
    const auto play = [](int32_t effect) { sound().play(effect); };
    if (moment == AtItsEnd) return play(kSlider);
    if (moment != Pressed || (kind != gui::Kind::Button && kind != gui::Kind::TextButton)) return;
    Game* const g = running_game();
    const auto pictures = [&] { return from_address<const char>(window->tell(id, gui::Kind{}, gui::Message::GetPictures)); };
    if (kind == gui::Kind::Button && g) {
        if (g->tabs() == window) return play(kSideBar);
        if (g->view() == Game::PizzaView) {
            if (const char* const file = pictures()) {
                constexpr const char* kKinds[] = {"06", "07X", "07Y", "07", "09", "11"};    // of ingredients, as in the names of their buttons' pictures
                if (!std::strncmp(file, "PB", 2))
                    for (size_t i = 0; i < std::size(kKinds); ++i) if (!std::strncmp(file + 2, kKinds[i], std::strlen(kKinds[i])))
                        return play(kFirstKind + int32_t(i));
                if (!std::strncmp(file, "ZUTABPB_", 8)) return play(kTakeIngredient);
            }
            enum { kClearButton = 1070, kRedoButton, kUndoButton, kTrashButton = 1083 };    // of the pizza's page
            if (g->main_window() == window) switch (id) {
            case kClearButton: return play(kClear);
            case kRedoButton: case kUndoButton: return play(kUndo);
            case kTrashButton: return play(kTrash);
            default: break;
            }
        }
    }
    if (const char* const file = pictures()) {
        if (!strncasecmp(file, "TABPB0", 6)) return play(kTextField);
        if (!strncasecmp(file, "PB2", 3) && std::strchr("24679", file[3])) return play(kArrow);
    }
    constexpr int32_t kFirstSilent = 7000, kLastSilent = 7010;
    if (id < kFirstSilent || id > kLastSilent) play(kButton);
}
} // namespace pc2::sim
