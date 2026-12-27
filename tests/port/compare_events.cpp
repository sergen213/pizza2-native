// What a running game does when the window system tells it something: keys, clicks on the maps, and the news of the game's own threads.
// The pages and dialogs that open are real, so everything native runs here against everything original.
#include "views.h"
#include <vector>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/map.h"
#include "sim/missions.h"
#include "sim/player.h"
#include "sim/restaurant.h"

namespace pc2::live {
using gui::Note;
using guest::addr;
using guest::ptr;
using guest::ref;
using guest::to_guest;
namespace {
uint32_t u(int32_t v) { return uint32_t(v); }
}
class EventsCompare : public ViewCompare {
protected:
    static inline uint32_t can_place;
    // In both copies, at the begin of a script.
    static void begin_script() {
        // The program around it has a repair in this function, so native code calls it by its address.
        replace(0x489180, [](guest::Call& c) { for (int i = 0; i < 6; ++i) record(c.args[i]); c.r.eax = can_place; }, 24);
        ref<int32_t>(0x57b9f0) = 1'000;                             // minutes until the game saves itself
    }
    static void event(uint32_t window, uint32_t id, uint32_t note, uint32_t value) { guest::call(0x4058d0, {window, id, note, value}); }
    static sim::Point& point(int32_t x, int32_t y) { return ref<sim::Point>(buffer + 0x1f00) = {x, y}; }
    static void write_down() {
        sim::Game& g = sim::game();
        record_state(g.page().get());
        record_state(g.dialog().get());
        for (const int32_t v : {g.view(), g.next_view_option(), g.clock().running, g.clock().step_ms}) record(u(v));
        record(g.shown_building().value);
        record(g.shown_restaurant().value);
        record(g.shown_person().value);
        if (g.dialog()) method(0x482890);
    }
};
TEST_F(EventsCompare, Keys) {
    start("third-quarter.piz");
    static constexpr int kKeys[] = {1, 2, 3, 4, 6, 0xb, 0xd, 0xf, 0x11, 0x13, 0x14, 0xc, 0x20, 'a', 'g', 'm', 0x130, 0x131, 0x132, 0x133, 0x134, 0x139, 0x13a, 0x13b, 0x13c, 0x13d, 0x13e,
                                    0x140, 0x141, 0x142, 0x190, 0x191, 0x192};
    for (int view = 1; view <= 9; ++view) for (const int cheats : {0, 1})
        same(std::format("view {}, cheats {}", view, cheats), [view, cheats] {
            begin_script();
            sim::Game& g = sim::game();
            for (const int paused : {0, 1}) for (const int page : {1, 3}) for (const int k : kKeys) {
                g.view() = view;
                g.paused() = paused;
                g.page_number(4) = page;
                ref<int32_t>(0x57c5b4) = cheats;
                ref<int32_t>(0x57c608) = 3;                         // no key of these is the next one of the secret word but Ctrl+L
                if (k % 3 == 0) g.shown_restaurant() = nullptr;
                event(0, 0, 14, u(k));
                record(u(k));
                record(u(ref<int32_t>(0x57c608)));
                write_down();
            }
        }, {.ignore = {{0x57c5fc, 4}}});                            // a variable of a function; the native one has its own
    // By itself: the native sounds and the original ones do not understand each other's output. The original has an address there, native code a number.
    CompareOptions output;
    on_guest([&] { output.ignore = {{ref<addr>(0x57ba0c) + 8, 4}}; });
    for (const int cheats : {0, 1})
        same("sound", [cheats] {
            begin_script();
            replace(0x542b50, [](guest::Call& c) { g_record.add("open"); ref<addr>(c.args[2]) = original_engine(); c.r.eax = 0; }, 0);
            ref<int32_t>(0x57c5b4) = cheats;
            for (int i = 0; i < 3; ++i) event(0, 0, 14, 0x13f), record(g_record.hash.value());
        }, output);
    same("secret word", [] {
        begin_script();
        for (const uint32_t k : {0x13u, 0x14u, 'x' + 0u, 0xfu, 0xcu, 0x10u, 0xbu}) { event(0, 0, 14, k); record(u(ref<int32_t>(0x57c5b4))); record(u(ref<int32_t>(0x57c608))); }
    });
    same("no secret word", [] { begin_script(); for (const uint32_t k : {0x14u, 0x13u, 0x13u, 0x14u, 0xcu, 0xfu}) event(0, 0, 14, k), write_down(); });
    static uint32_t answer;
    for (const uint32_t a : {0u, 1u})
        same(std::format("dialog, answer {}", a), [a] {
            begin_script();
            answer = a;
            static const addr handler = guest::make_thunk("dialog", [](guest::Call& c) {
                for (int i = 0; i < 3; ++i) record(c.args[i]);
                if (c.args[3] && c.args[1] % 2 == answer) ref<uint32_t>(c.args[3]) = 1;
                c.r.eax = 0;
            }, 0);
            sim::Game& g = sim::game();
            for (const int k : kKeys) {
                if (!g.dialog()) method(0x482b70, 5, words("Title"), words("Text"), 0);
                g.dialog()->handler = handler;
                event(0, 0, 14, u(k));
                record(u(k));
                write_down();
            }
            // Not without a dialog but with a window: the original then looks at a variable that it has never set.
            auto& film = *guest::ptr<gui::Window>(guest::call(port::window_functions()[size_t(sim::Window::Message)].builder, {words("")}));
            film.handler = handler;
            ref<addr>(0x57df90) = to_guest(&film);
            for (const int k : kKeys) event(0, 0, 14, u(k)), write_down();
        });
}
TEST_F(EventsCompare, News) {
    start("third-quarter.piz");
    static constexpr int32_t kNews[] = {-0x18684, -0x18683, -0x1862c, -0x18623, -0x18622, -0x1861a, -0x18619, -0x18618, -0x1860a, -0x18609, -0x18608, -0x18607, -0x18606, -0x18685, 23, 32, 31, 13};
    for (int view = 1; view <= 7; ++view)
        for (const bool in_menu : {false, true})
            same(std::format("view {}{}", view, in_menu ? ", in the menu" : ""), [view, in_menu] {
                begin_script();
                sim::Game& g = sim::game();
                g.windows_act() = g.rivals_act() = g.figures_act() = 0;     // the hour waits for the others
                const addr slot = ref<addr>(0x57c670);
                guest::call(0x54f0d5, {u(view)});                   // the seed
                for (int round = 0; round < 6; ++round) for (const int32_t n : kNews) {
                    if (n == -0x18622 && view != 1 && !in_menu) continue;   // draws the pages that are really open
                    g.view() = view;
                    ref<int32_t>(0x56b40c) = round % 2;
                    g.player(0)->tasks()->hours_left() = round % 2;
                    g.found_building() = round % 3 ? g.played_city().buildings().at<sim::Building>(round * 5) : nullptr;
                    g.dialog_value() = 0;
                    const addr typed = text("somebody", 0x1e00);
                    if (in_menu && n != -0x18609) ref<addr>(0x57c670) = 0;
                    event(0, 0, u(n), typed);
                    ref<addr>(0x57c670) = slot;
                    record(u(n));
                    write_down();
                }
            });
}
TEST_F(EventsCompare, StepOfTheGame) {
    start("third-quarter.piz");
    same("step", [] {
        for (int i = 0; i < 20; ++i) record(guest::call(0x481190, {}));
        for (int32_t i = 0; i < sim::game().people().count; ++i) if (sim::Person* const p = sim::game().person(i)) record(u(int32_t(p->state())));
        ref<addr>(0x57c670) = 0;
        record(guest::call(0x481190, {}));                          // in the main menu
    });
}
TEST_F(EventsCompare, Furniture) {
    start("third-quarter.piz");
    for (const int state : {0, 11}) same(std::format("state {}", state), [state] {
        begin_script();
        sim::Game& g = sim::game();
        sim::Restaurant& r = *g.company(g.own_company())->restaurants().at<sim::Restaurant>(0);
        g.view() = 4;
        g.shown_restaurant() = &r;
        g.shown_map() = r.map();
        sim::Map& map = *r.map();
        std::vector<int32_t> free_cells;                            // no wall and nothing on it
        for (int32_t i = 0; i < map.cell_count(); ++i) if (const auto* const s = map.cell(i)->state.get(); s && s->walkable && s->object.sprite < 0 && !s->figures) free_cells.push_back(i);
        record(u(int32_t(free_cells.size())));
        for (int n = 0; n < 12; ++n) {
            sim::Furniture& like = *r.furniture().at<sim::Furniture>(n * 3 % r.furniture().live);
            const int32_t cell = free_cells[size_t(n) * 5 % free_cells.size()];
            can_place = n % 4 != 3;
            g.page_number(4) = n % 5 ? 3 : 1;
            g.page_state() = state;
            g.ignores_click() = n == 6;
            const auto& under_mouse = *map.cell(free_cells[size_t(n) * 11 % free_cells.size()]);
            const int x = under_mouse.x - map.view_x(), y = under_mouse.y - map.view_y();
            event(0, 0, 18, to_guest(&point(x, y)));
            for (const int32_t v : {g.placed_column(), g.placed_row()}) record(u(v));
            g.placed_column() = cell % map.columns();
            g.placed_row() = cell / map.columns();
            g.placed_type() = like.type();
            g.placed_variant() = like.variant();
            map.ghost_sprite() = like.sprite();
            map.is_placing() = 1;
            event(0, 0, 15, to_guest(&point(x, y)));
            record(g.shown_furniture().value);
            record(u(g.placed_type()));
            record(u(int32_t(g.company(g.own_company())->money())));
            write_down();
        }
    });
}
TEST_F(EventsCompare, SmallMap) {
    start("third-quarter.piz");
    for (int view = 1; view <= 7; ++view) same(std::format("view {}", view), [view] {
        begin_script();
        sim::Game& g = sim::game();
        const auto* const w = ref<gui::MenuSystem>(menu).find(g.small_map_number());
        const auto feel = [&] { uint32_t n = 0; for (int32_t i = 0; i < w->count; ++i) { int32_t id; n += u(w->at(i, id)->feels_mouse); } record(n); record(u(w->count)); };
        const auto tell = [&](uint32_t id, uint32_t note, uint32_t value) {
            guest::call(0x481840, {to_guest(w), id, note, value});
            record(u(int32_t(g.drag())));
            record(u(g.person_was_chosen()));
            write_down();
        };
        g.view() = view;
        sim::List& buildings = g.played_city().buildings();
        for (int32_t i = 0; i < buildings.live; i += 3) {
            g.person_was_chosen() = 0;
            if (auto* const b = buildings.at<sim::Building>(i); b && b->door() != -1) tell(u(b->door()), 27, 0);
        }
        for (int32_t i = 0; i < w->count; ++i) { int32_t id; w->at(i, id); tell(u(id), 27, 0); }
        for (uint32_t note = 6; note <= 10; ++note) for (int y = 40; y < 160; y += 40) for (int x = 640; x < 760; x += 30) {
            g.view() = view;
            if (note == 8) g.drag() = x % 4 ? sim::Game::Drag::SmallMap : sim::Game::Drag::Map;
            sim::Point& p = point(x, y);
            tell(99'999, note, to_guest(&p));
            record(u(p.x));
            record(u(p.y));
            feel();
        }
        for (const uint32_t on : {0u, 1u, 0u}) { method(0x481d30, on); feel(); }
    });
}
} // namespace pc2::live
