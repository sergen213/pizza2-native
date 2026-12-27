// The beginning and the end of a game.
#include "sim/game_start.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <utility>
#include "sim/animation.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/drawing_ports.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game_queries.h"
#include "sim/game_windows.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/ingredient.h"
#include "sim/lock.h"
#include "sim/map_view.h"
#include "sim/messages.h"
#include "sim/number_display.h"
#include "sim/picture.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/random.h"
#include "sim/rivals.h"
#include "sim/screen.h"
#include "sim/sound.h"
#include "sim/view_saves.h"

namespace pc2::sim {
namespace {
Player& new_player() {
    Player* const p = static_cast<Player*>(host().allocate(Player::kBytes));
    p->create();
    return *p;
}
GameStartPorts* g_ports = nullptr;
constexpr int32_t kDrawingPeriod = 83, kStepPeriod = 200;       // ms
constexpr int32_t kNoTimer = -1;
constexpr uint32_t kRivalsBytes = 0x8ac, kCityBytes = 0x1158;

gui::MenuSystem& menu() { return *program().menu; }
Sound& sound() { return *program().sound; }

template <class T> T* allocate(uint32_t bytes = sizeof(T)) { return static_cast<T*>(host().allocate(bytes)); }
template <class T> T* new_object(Class c) {
    T* const t = allocate<T>(T::kBytes);
    t->vtable() = host().vtable(c);
    return t;
}
Lock* new_lock(const char* name) {
    Lock* const l = allocate<Lock>();
    l->create(name);
    return l;
}
Picture* load_picture(const char* file) {                       // not even a damaged file gives no picture
    Picture* const p = new_object<Picture>(Class::Picture);
    p->create(*program().display, *program().files, file);
    return p;
}

// ---- creation ------------------------------------------------------------------------------------------------------------
// The first page of every view.
void choose_pages(Game& g) {
    constexpr int32_t kViews = 8;
    const bool free_game = program().settings.free_game == 1;
    const int32_t pages[kViews] = {0, free_game ? 1 : 4, 10, 12, 1, 1, 3, has_saved_games() ? 1 : 2};
    for (int32_t v = 0; v < kViews; ++v) g.page_number(v) = g.last_page_number(v) = pages[v];
}
// A picture shows the places: every pixel that is not black is one, on the ring with the number of its colour.
void find_pizza_places(Game& g) {
    constexpr int32_t kWidth = 800, kHeight = 600;
    constexpr Point kTwiceTheMiddle{532, 548};
    std::memset(&g.ring(0), 0, sizeof(Game::Ring) * Game::kRings);
    Picture* const picture = load_picture("KI.PCX");
    const uint8_t* const pixels = picture->data().get();
    for (int32_t i = 0; i < kWidth * kHeight; ++i) {
        if (!pixels[i]) continue;
        Game::Ring& r = g.ring(pixels[i]);
        const Point p{i % kWidth, i / kWidth};
        r.places[r.half] = p;
        r.places[r.half + Game::kOpposite] = {kTwiceTheMiddle.x - p.x, kTwiceTheMiddle.y - p.y};
        ++r.half;
    }
    g_ports->destroy(picture);
}
} // namespace

void set_game_start_ports(GameStartPorts& p) { g_ports = &p; }
Object* load_background(const char* file) {
    Picture* const p = new_object<Picture>(Class::Picture);
    if (p->create(*program().display, *program().files, file)) return p;
    g_ports->destroy(p);
    return nullptr;
}
void add_city(Game& g, City& city, int32_t population, int32_t companies) {
    g.cities().add(&city);
    city.number() = g.cities().position_of(address_of(&city));
    city.create_buildings();
    city.create_suppliers();
    city.populate(population, companies);
    city.find_stations();
}
GameStartPorts& game_start_ports() { return *g_ports; }

void create_game(Game& g) {
    for (List* const l : {&g.cities(), &g.staff(), &g.people(), &g.cars(), &g.furniture_types()}) l->create(0);
    g.messages().vtable() = host().vtable(Class::Messages);
    g.messages().create();
    g.timers().create();
    g.vtable() = g_ports->game_vtable();
    create_ingredients(g);
    create_furniture_types(g.furniture_types());
    g.memory_mb() = 512;                                        // the original asked the system; there is enough
    g.video_memory_mb() = 64;
    g.rivals_wait() = g.windows_wait() = g.figures_wait() = 0;
    g.steps_timer() = g.drawing_timer() = kNoTimer;
    g.drag() = Game::Drag::None;
    g.person_was_chosen() = 0;
    g.restarts_figures() = g.town_height() = 0;
    g.unused_2d90() = -1;
    g.small_map_is_plain() = program().options.small_map_is_plain;
    constexpr const char* kLockNames[] = {"Game", "IsoRedraw", "PersonAnim", "MapAnim"};
    for (size_t i = 0; i < std::size(kLockNames); ++i) g.locks()[i] = new_lock(kLockNames[i]);
    g.shown_map() = nullptr;
    g.background() = nullptr;
    g.loading() = 0;
    g.clock_object() = nullptr;
    g.rivals() = nullptr;
    g.view_height() = 0;
    g.paused() = 1;
    g_ports->drag_distance() = {0, 0};
    choose_pages(g);
    g.pizza_mask() = load_picture("MASK.PCX");
    g.building_symbols() = load_animations(*program().display, *program().files, "MINSYM.ani");
    find_pizza_places(g);

    g.view() = g.next_view() = Game::CityView;
    g.shows_city() = 1;
    // Nothing is open, chosen or placed yet.
    for (Ptr<gui::Window>* const w : {&g.main_window(), &g.tabs(), &g.page(), &g.dialog(), &g.tutorial(), &g.dialog_owner()}) *w = nullptr;
    g.dialog_list() = nullptr;
    g.dialog_position() = g.dialog_subject() = 0;
    g.dialog_yes() = g.dialog_no() = -1;
    g.next_view_option() = g.glossary_topic() = g.page_state() = g.subject() = 0;
    g.shown_recipe() = nullptr;
    g.shown_restaurant() = nullptr;
    g.shown_building() = nullptr;
    g.shown_person() = nullptr;
    g.shown_furniture() = nullptr;
    g.shows_room() = g.placed_column() = g.placed_row() = g.placed_type() = -1;
    g.placed_direction() = g.placed_variant() = g.can_be_placed() = g.ignores_click() = 0;
    g.windows_act() = g.rivals_act() = g.figures_act() = 0;
    g.own_company() = g.user() = g.current_city() = g.ticks_of_slot() = g.people_left() = 0;
    g.unused_2f8() = g.unused_364() = 0;
    g.unused_360() = -1;
    set_daylight(g, program().options.brightness);
    std::fill_n(g.plane_origins(), kCompanies, -1);
    g_ports->game_slot() = &g;                                  // the clock and the computer players look there
    g.clock_object() = g_ports->create_clock();
    for (int32_t i = 0; i < kCompanies; ++i) {
        g.company(i) = nullptr;
        g.player(i) = nullptr;
    }
    Rivals* const rivals = allocate<Rivals>(kRivalsBytes);
    rivals->construct();
    g.rivals() = rivals;
    g.clock().step_ms = kClockStep;
    g.goes_on() = 1;
    g.money_display() = allocate<NumberDisplay>();
    g.money_display()->create(address_of(&menu()), "NUMBDNEW", "NUMBDNEWRED");
    g.drawing_timer() = g.timers().add(g_ports->drawing_function(), kDrawingPeriod, 0);
    constexpr Rect kPlace{635, 33, 128, 128};
    g.small_map_number() = int32_t(menu().open(kPlace, g_ports->small_map_handler()));
    menu().find(g.small_map_number())->add_canvas(kMapElement, 0, 0, kPlace.right, kPlace.bottom);
}

void destroy_game(Game& g) {
    const auto destroy = [](auto& p) {
        g_ports->destroy(reinterpret_cast<Object*>(p.get()));
        p = nullptr;
    };
    g.vtable() = g_ports->game_vtable();
    g.pause();
    menu().drop_events();
    destroy(g.rivals());                                        // these two have threads
    destroy(g.clock_object());
    destroy(drawing_ports().changed_area());
    menu().close(menu().find(g.small_map_number()));
    g_ports->destroy(g.building_symbols().get());
    g_ports->destroy(g.pizza_mask().get());
    if (NumberDisplay* const d = g.money_display().get()) {
        d->destroy();
        host().release(d);
    }
    close_tutorial(g);
    g.clear();
    for (int32_t i = 0; i < kIngredients; ++i) destroy(g.ingredient(i));
    List& types = g.furniture_types();
    for (int32_t i = 0, count = types.live; i < count; ++i) g_ports->destroy(types.at<Object>(i));
    types.clear();
    for (const uint32_t lock : {0x23c, 0x240, 0x244, 0x248}) g_ports->destroy(g.field<Ptr<Object>>(lock).get());
    // The authors compare the view with a page of the main menu, which it never is.
    if (g.view() != int32_t(MenuPage::PlaySavedGame)) program().settings.saved_game[0] = 0;
    g.timers().destroy();
    g.messages().destroy();
    for (const uint32_t list : {0x74, 0x58, 0x3c, 0x20, 0x04}) g.field<List>(list).destroy();
}

// ---- a new game ----------------------------------------------------------------------------------------------------------
namespace {
// The user may have chosen what a rival has, too.
void give_way_to_user(GameSettings& s) {
    constexpr int32_t kSpare = 6;
    const CompanyChoice& user = s.companies[0];
    for (int32_t i = 1; i < GameSettings::kCompanies; ++i) {
        CompanyChoice& c = s.companies[i];
        if (!c.takes_part) continue;
        if (c.colour == user.colour) c.colour = program().colours[kSpare];
        if (c.logo == user.logo) c.logo = program().logos[kSpare];
    }
}
// Points on talents by chance, up or down.
void change_talents(Player& p, int32_t points) {
    constexpr int32_t kTalents = 6, kMost = 3;
    const int32_t step = points < 0 ? -1 : 1;
    for (int32_t left = std::abs(points); left > 0;) {
        const uint32_t which = random().in_range(0, kTalents - 1);
        int32_t& talent = p.born_talents()[which];
        if (std::abs(talent + step) > kMost) continue;
        talent += step;
        --left;
    }
}
int32_t money_of(const GameSettings& s, City& city, int32_t number, int32_t usual) {
    constexpr int32_t kRival = 50'000;
    const int32_t percent = s.companies[number].money;          // the number of the company, not of the choice: a mistake when rivals were left out
    if (number > 0) return percent * kRival / 100;
    return s.free_game ? percent * usual / 100 : city.file().start_money;
}
void create_company(Game& g, const CompanyChoice& choice, int32_t number, int32_t money) {
    Company& c = *allocate<Company>(Company::kBytes)->create(number);
    g.company(number) = &c;
    std::strcpy(c.name(), choice.company_name);
    c.number() = number;
    c.colour() = kCompanyColours[choice.colour];
    c.logo() = choice.logo;
    c.money() = money;

    Player& p = new_player();
    g.player(number) = &p;
    p.company() = number;
    std::strcpy(p.name(), choice.player_name);
    std::ranges::copy(choice.talents, p.born_talents());
    if (number == 0) p.create_missions();
    else {
        p.become_computer();
        change_talents(p, choice.more_talent);
    }
    Employee& file = *allocate<Employee>(Employee::kBytes);     // the player himself, in the pictures
    file.create(-1, Profession::Manager);
    file.look() = choice.look;
    for (int part = 0; part < 4; ++part) file.portrait(part) = choice.portrait[part];
    p.record() = &file;
}
// Some cities have rivals with a character of their own.
void set_characters(Rivals& r, const CityFile& f) {
    struct Character { int32_t special; int16_t boldness, anger; };
    constexpr Character kCharacters[] = {{4, 30, 20}, {6, 60, 40}, {9, 90, 90}};
    const auto* const c = std::ranges::find(kCharacters, f.special, &Character::special);
    if (c == std::end(kCharacters)) return;
    for (int32_t i = 0; i <= f.rival_count; ++i) {
        r.rival(i).boldness() = c->boldness;
        r.rival(i).anger() = c->anger;
    }
}
// The more difficult the game, the later the user can choose his first recipes.
void find_first_recipes(Game& g, int32_t count, int32_t difficulty) {
    constexpr float kShare = 1.0f / 11;
    const int32_t users_turn = std::min(int32_t(double(count - 1) * difficulty * kShare + 0.5), count - 1);
    int32_t order[kCompanies], next = 1;
    for (int32_t i = 0; i < count; ++i) order[i] = i == users_turn ? 0 : next++;
    for (int32_t i = 0; i < count; ++i) {
        g.company(order[i])->start_campaign();
        show_loading_progress(50 * (i + 1) / count + 50);
    }
}
void fill_new_game(Game& g, GameSettings& settings) {
    give_way_to_user(settings);
    City& city = *allocate<City>(kCityBytes);
    city.create(settings.city);
    const auto companies = int32_t(std::ranges::count_if(settings.companies, [](const CompanyChoice& c) { return c.takes_part != 0; }));
    add_city(g, city, settings.free_game ? settings.population : city.file().population, companies);
    if (!settings.free_game) {
        city.propose_settings();
        for (int32_t i = 0; i < GameSettings::kCompanies; ++i) {
            CompanyChoice& c = settings.companies[i];
            c.takes_part = i <= city.file().rival_count;
            if (c.takes_part) c.money = 100;
        }
    }
    sound().enter_town();
    show_loading_progress(50);

    const int32_t usual_money = start_money(settings.difficulty);
    int32_t count = 0;
    for (const CompanyChoice& c : settings.companies) {
        if (!c.takes_part) continue;
        create_company(g, c, count, money_of(settings, city, count, usual_money));
        ++count;
    }
    if (settings.mission > 0 && !settings.free_game) {
        constexpr int32_t kLastMission = 9, kLeastMoney = 40'000;
        g.player(0)->take_choice();
        if (settings.mission == kLastMission) {
            int32_t& money = g_ports->campaign_money();
            money = std::max(money, kLeastMoney);
            g.company(0)->money() = money;
        }
    }
    g.rivals()->start_game();
    g.rivals()->sleep_at_start();
    if (!settings.free_game) {
        g.rivals()->place_police(city.file().police_count);
        set_characters(*g.rivals(), city.file());
    }
    find_first_recipes(g, count, settings.difficulty);
    show_small_labels(g);
}
} // namespace

void begin_new_game(Game& g) {
    GameSettings& s = program().settings;
    if (!s.city[0]) std::strcpy(s.city, "lon");
    show_loading_progress(20);
    {
        const Locked figures(g.figures_lock());
        if (!s.saved_game[0]) fill_new_game(g, s);
    }
    show_loading_progress(100);
    g.steps_timer() = g.timers().add(g_ports->step_function(), kStepPeriod, 0);
    sound().enter_city();
}

// ---- the loop ------------------------------------------------------------------------------------------------------------
namespace {
void tell_damaged(const char* part) {
    char text[256];
    std::snprintf(text, sizeof text, "Invalid savegame !\nErrorpos:%s", part);
    const char* const ok[] = {menu().box.ok.get()};
    menu().ask(text, ok);
}
void load_game(Game& g, GameSettings& s) {
    using Pointer = ScreenHost::Pointer;
    const uint32_t file = g_ports->open_saved_game(s.saved_game);
    if (!file) return;
    screen_host().show_pointer(Pointer::Hourglass);
    const char* damaged_part;
    {
        g.pause();
        g.lock(false);
        const Locked figures(g.figures_lock());
        damaged_part = g_ports->load(g, file);
    }
    g_ports->close_saved_game(file);
    screen_host().show_pointer(Pointer::Arrow);
    if (damaged_part) {                                         // the game begins as a new one, if there is enough left of it
        tell_damaged(damaged_part);
        g.unlock();
        if (g.load_destroyed_it()) gui::ports().end_program();
        s.saved_game[0] = 0;
        return;
    }
    g.unlock();
    change_view(g, Game::CityView, 0);
    std::strcpy(s.saved_game, GameSettings::kLoaded);
}
void let_windows_act(Game& g) {                                 // input, events, drawing; computer players wait
    if (!g.windows_act()) {
        const Locked others(g.rivals_lock());
        g.windows_act() = 1;
    }
    menu().run_once(true);
    g.windows_act() = 0;
}
} // namespace

void step_game() { if (Game* const g = g_ports->game_slot().get()) g->step(g_ports->step_phase()); }

void run_game() {
    ProgramState& program = sim::program();
    GameSettings& s = program.settings;
    g_ports->show_loading();
    show_loading_progress(5);
    Game& g = *allocate<Game>(kGameBytes);
    create_game(g);
    show_loading_progress(15);
    if (s.saved_game[0]) load_game(g, s);
    else if (s.mission > 0 && !s.free_game) g_ports->set_year(*g.clock_object(), g_ports->campaign_year() + 1);
    begin_new_game(g);
    end_loading();

    bool is_first = true;
    while (g.goes_on() && !g_ports->wait_in_game()) {
        g_ports->change_scene(g);
        let_windows_act(g);
        if (std::exchange(is_first, false)) {
            g.resume();
            menu().show(g.small_map_number());
        }
    }

    program.is_busy = 1;
    sound().stop_music();
    stop_timers(g);
    close_all_windows(g, -1);
    close_tutorial(g);
    destroy_game(g);
    host().release(&g);
    g_ports->game_slot() = nullptr;
    program.is_busy = 0;
}
} // namespace pc2::sim
