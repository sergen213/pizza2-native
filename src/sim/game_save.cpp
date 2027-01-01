// Saving and loading a game.
#include <array>
#include <cstring>
#include "sim/branch_views.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/city_work_ports.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_ports.h"
#include "sim/game_start.h"
#include "sim/game_windows.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/map_view.h"
#include "sim/messages.h"
#include "sim/object_windows.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/recipe.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/save_head.h"
#include "sim/settings.h"
#include "sim/sound.h"
#include "sim/sprite_library.h"
#include "sim/view_pages_town.h"
#include "sim/window_ports.h"

// Saved games: docs/save-compatibility.md describes the files.
namespace pc2::sim {
namespace {
constexpr int32_t kVersion = 46, kOldestVersion = 41, kEndMark = 0x2a;
constexpr int32_t kMostStaff = 999'999, kMostPeople = 100'000;  // more means a damaged file

// Where in the file the sections end.
struct Directory { int32_t cities, maps, staff, players, cars, companies, people, file; };

// The pages of all views, what is shown, and what the user is placing.
auto fields_in_file(Game& g) {
    constexpr size_t kPages = 8;                                // one for every view, and one more
    return std::to_array<SavedField>({
        saved(&g.page_number(0), kPages), saved(&g.last_page_number(0), kPages), saved(g.page_state()), saved(g.next_view()), saved(g.own_company()),
        saved(g.user()), saved(g.current_city()), saved(g.glossary_topic()), saved(g.unused_2f8()), saved(g.shows_room()), saved(g.placed_column()),
        saved(g.placed_row()), saved(g.placed_direction()), saved(g.placed_type()), saved(g.placed_variant()), saved(g.ticks_of_slot()), saved(g.unused_364()),
        saved(g.people_left()), saved(g.unused_360()), saved(g.can_be_placed()), saved(g.ignores_click()), saved(g.unused_2d90()),
    });
}

template <class T> T* allocate(uint32_t bytes = T::kBytes) { return static_cast<T*>(host().allocate(bytes)); }
bool flies(AnimationSet& planes, int32_t plane) { return plane >= 0 && plane < planes.capacity() && planes.animations()[plane].running; }

template <class T, class Write> void save_list(Writer& out, const List& l, Write write) {
    const int32_t count = l.count;
    out.put(count);
    for (int32_t i = 0; i < count; ++i) {
        int32_t id = 0;
        T* const o = from_address<T>(l.find(i, &id));
        out.put(id);
        write(o);
    }
}
template <class T> void delete_items(List& l) {
    for (int32_t i = 0, n = l.count; i < n; ++i) if (T* const o = l.at<T>(i)) host().destroy(o);
    l.clear();
}
City* load_city(Reader& in) {
    City* const c = allocate<City>();
    c->create(in);
    return c;
}
// What the user has chosen on the pages of the menus.
constexpr void (*kSavePage[])(Writer&) = {save_create_recipe_view, save_recipe_book_view, save_automatic_recipes_view, save_menu_card_view,
    save_recipe_statistics, save_balance,
                                          save_branches, save_staff_statistics, save_information_view, save_decorator_view, save_furnishing_view,
                                          save_chosen_supplier};
constexpr void (*kLoadPage[])(Reader&) = {load_create_recipe_view, load_recipe_book_view, load_automatic_recipes_view, load_menu_card_view,
    load_recipe_statistics, load_balance,
                                          load_branches, load_staff_statistics, load_information_view, load_decorator_view, load_furnishing_view,
                                          load_chosen_supplier};
// Of the houses, on the small map. False: its window has no map.
bool clear_labels(Game& g) {
    gui::Window* const w = window_ports().menu().find(g.small_map_number());
    if (!w) return true;
    for (int32_t i = w->count - 1; i >= 0; --i) {
        int32_t id = 0;
        w->at(i, id);
        if (id != kMapElement) w->remove(id);
    }
    gui::Canvas* const map = w->canvas(kMapElement);
    if (!map) return false;
    map->clear();
    w->changed_all = 1;
    return true;
}
} // namespace

void Game::save(Writer& out) {
    GamePorts& ports = game_ports();
    const int32_t begin = ports.position(out);
    Directory directory{};
    out.put(directory);
    out.put(kVersion);
    out.write(&city_work_ports().settings(), sizeof(GameSettings));
    for (const SavedField& f : fields_in_file(*this)) out.write(f.at, f.bytes);
    for (const auto save_page : kSavePage) save_page(out);
    save_clock(clock(), ports.start_year(), out);
    messages().save(out);
    SpriteLibrary& library = map_ports().library();
    library.write_names(out);
    const int32_t count = library.maps().count;
    out.put(count);
    for (int32_t i = 0; i < count; ++i) {
        Map* const m = library.maps().at<Map>(i);
        out.put(library.maps().id_of(address_of(m)));
        m->save(out);
    }
    directory.maps = ports.position(out);
    save_list<Employee>(out, staff(), [&](Employee* e) { e->save(out); });
    directory.staff = ports.position(out);
    const int32_t towns = cities().count;
    out.put(towns);
    for (int32_t i = 0; i < towns; ++i) cities().at<City>(i)->save(out);
    directory.cities = ports.position(out);
    save_list<Person>(out, people(), [&](Person* p) { p->save(out); });
    directory.people = ports.position(out);
    save_list<Car>(out, cars(), [&](Car* c) { c->save(out); });
    directory.cars = ports.position(out);
    for (int32_t i = 0; i < kCompanies; ++i) {
        out.put(int32_t(bool(player(i))));
        if (player(i)) player(i)->save(out);
    }
    directory.players = ports.position(out);
    for (int32_t i = 0; i < kCompanies; ++i) {
        out.put(int32_t(bool(company(i))));
        if (company(i)) company(i)->save(out);
    }
    directory.companies = ports.position(out);
    rivals()->save(out);
    out.put(int32_t(bool(shown_restaurant())));
    if (shown_restaurant()) {
        out.put(shown_restaurant()->company());
        out.put(shown_restaurant()->number());
    }
    save_planes(out);
    out.put(kEndMark);
    directory.file = ports.position(out);
    ports.go_to(out, begin);
    out.put(directory);
    ports.go_to(out, directory.file);
}

namespace {
// Showing the progress delivers messages. The clock ends the step in which it was stopped, and with it perhaps an hour: up to three seconds after
// the user has opened the page with the saved games. The original then works that hour with companies that are already deleted.
struct EventsIgnored {
    EventsIgnored() { ignore_game_events(true); }
    ~EventsIgnored() { ignore_game_events(false); }
};
// The parts of the file after each other. They return false when the file is damaged; reached is where.
struct Loading {
    Game& game;
    Reader& in;
    Game::LoadStage& reached;
    const Directory directory;
    GamePorts& ports = game_ports();
    using Stage = Game::LoadStage;

    void progress() const { ports.show_progress(directory.file > 0 ? ports.position(in) * 80 / directory.file + 20 : 20); }
    bool goes_on_at(int32_t place, Stage next) {
        if (ports.position(in) != place) return false;
        reached = next;
        return true;
    }
    bool each(int32_t count, bool shows_progress, auto load_one) {
        for (int32_t i = 0; i < count; ++i) {
            load_one();
            if (ports.has_failed(in)) return false;
            if (shows_progress) progress();
        }
        return true;
    }
    void maps() {
        SpriteLibrary& library = map_ports().library();
        library.read_renumbering(in);
        for (int32_t left = in.get<int32_t>(); left > 0; --left) {
            const int32_t id = in.get<int32_t>();
            Map* const m = allocate<Map>();
            m->vtable() = host().vtable(Class::Map);
            m->create(library, in);
            id == -1 ? library.maps().add(m) : library.maps().add(address_of(m), id);
            progress();
        }
    }
    bool staff() {
        reached = Stage::Staff;
        if (ports.position(in) != directory.maps) return false;
        const int32_t count = in.get<int32_t>();
        return count <= kMostStaff && count >= 0 && each(count, true, [&] {
            const int32_t id = in.get<int32_t>();
            Employee* const e = allocate<Employee>();
            e->vtable() = host().vtable(Class::Employee);
            e->load(in);
            game.staff().add(address_of(e), id);
        });
    }
    bool cities() {
        if (!goes_on_at(directory.staff, Stage::Cities)) return false;
        return each(in.get<int32_t>(), true, [&] { game.cities().add(load_city(in)); });
    }
    bool people() {
        if (!goes_on_at(directory.cities, Stage::People)) return false;
        const int32_t count = in.get<int32_t>();
        return count <= kMostPeople && count >= 0 && each(count, true, [&] {
            const int32_t id = in.get<int32_t>();
            Person* const p = static_cast<Person*>(host().allocate(Person::kBytes));
            p->create(in);
            game.people().add(address_of(p), id);
            p->id() = id;
        });
    }
    bool cars() {
        if (!goes_on_at(directory.people, Stage::Cars)) return false;
        const int32_t count = in.get<int32_t>();
        const bool complete = count <= kMostPeople && count >= 0 && each(count, false, [&] {
            const int32_t id = in.get<int32_t>();
            Car* const c = allocate<Car>();
            c->load(in);
            game.cars().add(address_of(c), id);
        });
        if (complete) progress();
        return complete;
    }
    bool players() {
        if (!goes_on_at(directory.cars, Stage::Players)) return false;
        int32_t number = 0;
        return each(kCompanies, true, [&] {
            const bool there = in.get<int32_t>() != 0;
            Player* const p = there ? static_cast<Player*>(host().allocate(Player::kBytes)) : nullptr;
            if (p) p->create(in);
            game.player(number++) = p;
        });
    }
    bool companies() {
        if (!goes_on_at(directory.players, Stage::Companies)) return false;
        int32_t number = 0;
        return each(kCompanies, true, [&] {
            const bool there = in.get<int32_t>() == 1;
            Company* const c = there ? allocate<Company>()->load(in) : nullptr;     // it is in the game only when it is complete
            game.company(number++) = c;
        });
    }
    bool rest() {
        reached = Stage::ComputerPlayers;
        game.rivals()->load(in);
        if (in.get<int32_t>() == 1) {
            const int32_t owner = in.get<int32_t>(), number = in.get<int32_t>();
            game.shown_restaurant() = game.company_or_none(owner)->restaurants().at<Restaurant>(number);
        } else game.shown_restaurant() = nullptr;
        game.load_planes(in);
        const int32_t mark = in.get<int32_t>();
        progress();
        if (mark == kEndMark) return true;
        reached = Stage::FileSize;
        return false;
    }
};
// What is not in the file, or may not fit together there.
void complete_loaded_game(Game& g) {
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = g.company(i).get();
        if (!c) continue;
        for (Restaurant* r : items<Restaurant>(c->restaurants())) {
            r->update_company_sign();
            r->check_menu();
            r->check_staff();
            r->check_stock();
            r->check_equipment();
            r->staff_changed();
        }
        c->show_posters();
    }
    if (!g.player(0)->tasks()->is_over()) show_tutorial(g, true);
    else close_tutorial(g);
    g.rivals()->find_companies();
    window_ports().sound().enter_town();
    show_small_labels(g);
    draw_small_map(g);
    g.played_city().list_visitors();
    // Games that were saved while somebody was on his way off the map: he comes back to where he was last.
    for (int32_t i = 0; i < g.people().count; ++i) if (Person* const p = g.people().at<Person>(i)) p->find_back();
    for (int32_t i = 0; i < g.cars().count; ++i) if (Car* const c = g.cars().at<Car>(i); c && c->map()->is_lost(*c->figure())) {
        c->map()->end_way(*c->figure());
        c->move_somewhere();
    }
}
} // namespace
bool Game::load(Reader& in, LoadStage& reached) {
    const EventsIgnored until_the_end;
    GamePorts& ports = game_ports();
    load_destroyed_it() = 0;
    reached = LoadStage::Begin;
    rivals()->forget_minds();
    clear();
    Loading file{*this, in, reached, in.get<Directory>()};
    if (file.directory.file == 0) return false;                 // the save was never finished
    in.read(&ports.save_version(), 4);
    reached = LoadStage::Version;
    if (ports.save_version() < kOldestVersion) return false;
    reached = LoadStage::Data;
    in.read(&city_work_ports().settings(), sizeof(GameSettings));
    for (const SavedField& f : fields_in_file(*this)) in.read(f.at, f.bytes);
    for (const auto load_page : kLoadPage) load_page(in);
    load_destroyed_it() = 1;                                    // unless the end of the file is reached
    load_clock(clock(), ports.save_version(), ports.start_year(), in);
    messages().load(in);
    file.maps();
    if (!file.staff() || !file.cities() || !file.people() || !file.cars() || !file.players() || !file.companies() || !file.rest()) return false;
    complete_loaded_game(*this);
    return true;
}

bool Game::save_to(const char* title, int32_t number) {
    GamePorts& ports = game_ports();
    const bool was_running = !paused();
    if (was_running) pause();
    lock(false);
    SaveHead header{};
    ports.show_waiting(true);
    header.hour = clock().hour;
    header.minute = clock().shown_step * 5;
    header.quarter = clock().shown_quarter;
    header.year = clock().year;
    ports.write_now(title ? nullptr : header.title, &header.saved_at);
    if (title) std::strcpy(header.title, title);
    header.unused_e8 = SaveHead::kUnusedValue;
    header.magic = SaveHead::kMagic;
    for (int32_t i = 0; i < kCompanies; ++i) {
        Company* const c = company_or_none(i);
        if (!c) continue;
        header.places[i] = is_own(c) ? SaveHead::User : SaveHead::SomebodyElse;
        ++header.companies;
        if (!is_own(c)) continue;
        std::strcpy(header.company, c->name());
        std::strcpy(header.player, c->leader()->name());
    }
    bool saved = false;
    if (Writer* const out = ports.create_save(!title, number)) {
        out->put(header);
        save(*out);
        saved = ports.close(out);
    }
    ports.show_waiting(false);
    unlock();
    if (was_running) resume();
    return saved;
}

void Game::clear() {
    GamePorts& ports = game_ports();
    {
        const Locked l(figures_lock());
        shown_map() = nullptr;
        host().destroy(background().get());
        background() = nullptr;
        stop_planes();
    }
    messages().clear();
    shown_recipe() = nullptr;
    shown_restaurant() = nullptr;
    unused_360() = -1;
    close_tutorial(*this);
    ports.shown_recipe() = nullptr;
    for (int32_t i = 0; i < kCompanies; ++i) {
        host().destroy(player(i).get());
        player(i) = nullptr;
    }
    delete_items<Person>(people());
    for (int32_t i = 0; i < kCompanies; ++i) {
        host().destroy(company(i).get());
        company(i) = nullptr;
    }
    delete_items<City>(cities());
    delete_items<Car>(cars());
    delete_items<Employee>(staff());
    map_ports().library().maps().clear();                       // cities and restaurants have deleted them
    if (!clear_labels(*this)) return;                          // the game is not paused then
    paused() = 1;
    host().destroy(background().get());
    background() = nullptr;
}

// Planes that tow advertising, at most one for every company.
void Game::save_planes(Writer& out) {
    SpriteLibrary& library = map_ports().library();
    AnimationSet& planes = *library.planes();
    for (int32_t i = 0; i < kCompanies; ++i) {
        const int32_t plane = library.company_planes()[i];
        out.put(int32_t(flies(planes, plane)));
        if (!flies(planes, plane)) continue;
        int32_t x = 0, y = 0;
        planes.any_position(plane, x, y);
        out.put(x);
        out.put(y);
        out.put(planes.named_sequence(plane));
        out.put(plane_origins()[i]);
    }
}
void Game::stop_planes() {
    SpriteLibrary& library = map_ports().library();
    for (int32_t i = 0; i < kCompanies; ++i) {
        const int32_t plane = library.company_planes()[i];
        if (!flies(*library.planes(), plane)) continue;
        library.planes()->stop(plane);
        plane_origins()[i] = -1;
    }
}
void Game::load_planes(Reader& in) {
    stop_planes();
    SpriteLibrary& library = map_ports().library();
    AnimationSet& planes = *library.planes();
    for (int32_t i = 0; i < kCompanies; ++i) {
        const int32_t plane = library.company_planes()[i];
        if (in.get<int32_t>() != 1) continue;
        const int32_t x = in.get<int32_t>(), y = in.get<int32_t>();
        planes.set_position(plane, x, y);
        planes.start(plane, in.get<int32_t>());
        in.get(plane_origins()[i]);
    }
}
} // namespace pc2::sim
