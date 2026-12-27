// The windows of the main menu, the results of a game, the tabs of the views and the dialogs.
#include "views.h"
#include <fstream>
#include <gtest/gtest-spi.h>
#include <set>
#include <span>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game_end.h"
#include "sim/gui_text.h"
#include "sim/map.h"
#include "sim/menu_windows.h"
#include "sim/messages.h"
#include "sim/new_list.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/texts.h"

namespace pc2::live {
using gui::Note;
using guest::addr;
using guest::ref;
using guest::to_guest;
using sim::Window;
namespace {
constexpr addr kMainMenu = 0x476920, kMainMenuEvent = 0x4ceb80, kBriefing = 0x474df0, kBriefingEvent = 0x4cdcb0;
constexpr int32_t kBriefingText = 1068;
constexpr int32_t kGameEnds[] = {0, 1, 2, 3, 4, 5, 6, 7, 8};
// The end of a free game enters the user in the records. The original never frees what it makes for that: names and all points.
constexpr int32_t kEndsWithoutRecord[] = {0, 1, 2, 3, 6, 7, 8}, kEndsWithRecord[] = {4, 5};
constexpr addr kFreedGroup = 0x585bcc;                      // of the small heap of the C library: only its functions for getting and freeing use it
const CompareOptions kWithoutHeap{.ignore = {{guest::kArenaBase, guest::kArenaEnd - guest::kArenaBase}, {kFreedGroup, 4}}};
int32_t& game_end() { return ref<int32_t>(0x57c5c0); }
int32_t& next_page() { return ref<int32_t>(0x56386c); }
sim::MenuState& state() { return ref<sim::MenuState>(0x57dd00); }
sim::GameSettings& settings() { return ref<sim::GameSettings>(0x57bb20); }
sim::UserOptions& options_of_user() { return ref<sim::UserOptions>(0x57b8a8); }

sim::List* lines(int count) {
    sim::List* const list = sim::new_list();
    for (int i = 0; i < count; ++i) {
        const uint32_t e = guest::call(0x54e221, {0x58});
        guest::thiscall(0x403300, e, {to_guest(std::strcpy(guest::ptr<char>(guest::alloc(32)), std::format("Line {}", i).c_str())), uint32_t(i * 7), i % 3 ? 0xffu : 0xff00u});
        list->add(guest::ptr<void>(e));
    }
    return list;
}
} // namespace

class MenuCompare : public ViewCompare {
protected:
    static addr handler_of(Window w) { return port::window_functions()[size_t(w)].handler; }
    static gui::Window* find_event(addr handler) {
        auto& m = ref<gui::MenuSystem>(menu);
        for (int32_t i = m.count - 1; i >= 0; --i) if (m.windows[i] && m.windows[i]->handler == handler) return m.windows[i].get();
        return nullptr;
    }
    // Everything but the functions of these windows is native in both copies: native code reads files in other portions than the original, which
    // changes the places of everything in the heap.
    static void only_menus_differ() {
        if (&mine() != records[0]) return;
        records[1] = records[0];
        part->use();
        for (const port::Replacement& f : port::menu_view_functions()) std::ranges::copy(f.expected, guest::ptr<uint8_t>(f.function));
    }
    // Takes away what a copy cannot do. In the script, so that both copies have it.
    static void begin_script() {
        only_menus_differ();
        clear_new_memory();
        ref<addr>(0x55c094) = guest::stdcall_thunk<+[](uint32_t e) { record(e); return 1u; }>("SetEvent");
        // The program ends, so notices and films do not wait for the user.
        ref<addr>(0x55c090) = guest::stdcall_thunk<+[](uint32_t e, uint32_t) { return e == ref<uint32_t>(0x57c0d8) ? 0u : 0x102u; }>("WaitForSingleObject");
        write_records(1 << 30, 1 << 30, 1 << 30);           // the original crashes when the user becomes the second
    }
    // The original takes memory for every setting that it reads and frees it again; native code does not. The next owners of that memory leave
    // some of it as it was, so new memory is always cleared here, also what lies behind a text.
    static void clear_new_memory() {
        static addr make;
        make = guest::hook(0x551f9d, "malloc", [](guest::Call& c) {
            c.r.eax = guest::call(make, {c.args[0], c.args[1]});
            constexpr uint32_t kLargestSmall = 0x3f8;               // these are multiples of 16 bytes, with 8 for the size before and behind them
            const uint32_t n = c.args[0];
            if (c.r.eax) std::memset(guest::ptr(c.r.eax), 0, n <= kLargestSmall ? ((n + 8 + 15) & ~15u) - 8 : n);
        }, 0, 5);
    }
    static void press_end_buttons(Window kind, const std::function<void()>& open_it, int32_t first, std::span<const int32_t> ends) {
        for (const int32_t end : ends) for (const int32_t button : {first, first + 1}) {
            game_end() = end;
            sim::game().goes_on() = 1;
            next_page() = 0;
            sim::game().next_view() = 0;
            if (!find(kind)) open_it();
            send(*find(kind), {button, Note::Button, 1});
            record(uint32_t(sim::game().next_view()));
        }
    }
    static addr record_name() { return text(std::format("{}.hi", sim::game().played_city().short_name()).c_str(), 0x1a00); }
    static void write_records(int32_t first, int32_t second, int32_t third) {
        const addr r = guest::alloc(sizeof(sim::Records));
        for (uint32_t i = 0; i < sizeof(sim::Records); i += 4) ref<uint32_t>(r + i) = 0x41414141 + i;  // so that what lies behind a name is seen
        auto& records = ref<sim::Records>(r);
        const int32_t points[] = {first, second, third};
        for (int i = 0; i < 3; ++i) {
            std::strcpy(records.places[i].name, i == 0 ? "The first of them" : i == 1 ? "Second" : "The one behind");
            records.places[i].points = points[i];
        }
        guest::call(0x4cba60, {record_name(), r});
    }
    static int32_t points_of_user() {
        const addr best = guest::alloc(32);
        std::memset(guest::ptr(best), 0, 32);
        method(0x48d530, best);
        return ref<sim::Score>(ref<addr>(best + 4 * uint32_t(sim::game().company(sim::game().own_company())->number()))).sums.total;
    }
    // With PC2_FIRST_STEP a failed script is run again to find the first step after which something is different.
    struct Enough {};
    static inline int steps, last_step = 1 << 30;
    static void step() { if (++steps > last_step) throw Enough{}; }
    static void fill(addr function, gui::Window& w) {
        step();
        guest::call(function, {to_guest(&w)});
    }
    static gui::Window& open(addr builder) {
        step();
        const addr room = text("", 0x1f00);
        auto& w = ref<gui::Window>(guest::call(builder, {room}));
        call(0x523d60, {ref<uint32_t>(room)});
        return w;
    }
    static gui::Window& open(Window kind) { return open(port::window_functions()[size_t(kind)].builder); }
    static uint32_t help() { return text("What it does", 0x1800); }
    static uint32_t other() { return text("Somebody", 0x1900); }
    static void write_down(gui::Window* w) {
        record_state(w);
        for (const int32_t v : {game_end(), next_page(), state().notice_is_read, int32_t(sim::game().goes_on())}) record(uint32_t(v));
    }
    static constexpr uint32_t kEventMark = 0x5e000000;
    static void send(gui::Window& w, const Event& e) {
        step();
        const addr handler = w.handler;
        record(kEventMark | uint32_t(e.id));
        record(uint32_t(e.note));
        guest::call(handler, {to_guest(&w), uint32_t(e.id), uint32_t(e.note), e.value});
        write_down(find_event(handler));
    }
    // By the user: hidden elements, and buttons that are locked.
    static bool cannot_be_reached(gui::Window& w, const Event& e) {
        const gui::Element* const element = w.position_of(e.id) >= 0 ? w.find(e.id) : nullptr;
        return element && (!element->visible || (e.note == Note::Button && element->locked));
    }
    static std::vector<Event> notes_of(gui::Window& w) {
        std::vector<Event> all = every_event(w);
        for (Event& e : all) if (e.note == Note::Hover || e.note == Note::Edit || e.note == Note::EditCancel) e.value = e.value ? other() : help();
        return all;
    }
    static void send_all(addr handler, const std::function<void()>& open_it, const std::vector<Event>& more = {}, const std::function<void()>& before = {}, bool closes = false) {
        gui::Window* w = find_event(handler);
        if (!w) {
            open_it();
            w = find_event(handler);
        }
        record(w != nullptr);
        std::vector<Event> all = notes_of(*w);
        all.insert(all.end(), more.begin(), more.end());
        for (const Event& e : all) {
            if (!(w = find_event(handler))) {
                open_it();
                w = find_event(handler);
            }
            if (before) before();
            if (cannot_be_reached(*w, e)) continue;
            send(*w, e);
            if (e.note == Note::WindowHide && closes && (w = find_event(handler))) call(0x526700, {to_guest(w)});
        }
    }
    static void script(const std::string& what, const std::function<void()>& s, CompareOptions o = {}) {
        const auto run = [&](int last) {
            same(what, [&] {
                begin_script();
                steps = 0;
                record(uint32_t(sim::game().view()));
                last_step = last;
                try { s(); } catch (Enough) {}
            }, o);
        };
        if (!std::getenv("PC2_FIRST_STEP")) return run(1 << 30);
        const auto fails = [&](int last) {
            testing::TestPartResultArray results;
            testing::ScopedFakeTestPartResultReporter reporter(testing::ScopedFakeTestPartResultReporter::INTERCEPT_ALL_THREADS, &results);
            run(last);
            return results.size() > 0;
        };
        if (!fails(1 << 30)) return;
        int good = 0, bad = 1;
        while (bad < 1 << 20 && !fails(bad)) good = bad, bad *= 2;
        while (bad - good > 1) (fails((good + bad) / 2) ? bad : good) = (good + bad) / 2;
        std::cout << what << ": different after step " << bad << "\n";
        run(bad);
        const Records& r = *records[0];
        for (uint32_t i = r.count; i-- > 0;) if (r.entries[i].value >> 24 == kEventMark >> 24) {
            std::cout << "it is note " << r.entries[i + 1].value << " of " << (r.entries[i].value & 0xffffff) << "\n";
            break;
        }
    }
    void save_games(int count) {                            // files in the list
        namespace fs = std::filesystem;
        const fs::path from = dir / "Save/Games/save_999.piz", kept = dir / "kept.piz";
        if (!fs::exists(kept)) fs::copy_file(from, kept);
        fs::remove_all(dir / "Save/Games");
        fs::create_directories(dir / "Save/Games");
        for (int i = 0; i < count; ++i) fs::copy_file(kept, dir / std::format("Save/Games/save_{:03}.piz", i));
    }
};

// ---- dialogs -------------------------------------------------------------------------------------------------------------------------
TEST_F(MenuCompare, Requests) {
    start("third-quarter.piz");
    for (const uint32_t first : {0u, 1u}) for (const uint32_t characters : {0u, 1u, 2u}) for (const uint32_t no : {0u, 12u})
        script(std::format("text {} {} {}", first, characters, no), [=] {
            send_all(handler_of(Window::Request), [=] { method(0x4833b0, first, 11, words("Title"), words("Text"), words("A value"), no, 0, characters); }, {{1077, Note::Button, 1}, {1076, Note::Button, 1}});
        });
}
TEST_F(MenuCompare, Lists) {
    start("third-quarter.piz");
    for (const int count : {1, 5, 13, 14, 40}) for (const int32_t no : {0, -1})
        script(std::format("list of {}, {}", count, no), [=] {
            const auto open_it = [=] {
                method(0x483210, 11, words("Title"), words("Subtitle"), to_guest(lines(count)), 2, 0);
                sim::game().dialog_no() = no;
            };
            send_all(handler_of(Window::ChooseFromList), open_it);
            const addr answer = text("", 0x1a00);
            for (const int32_t marked : {-1, 0, 1, 4, 11, 12}) for (const int32_t key : {303, 304, 309, 310, 13, 65}) {
                if (key == 13 && marked >= count) continue;    // the marked line can always be seen
                if (!sim::game().dialog()) open_it();
                ref<int32_t>(0x56b154) = marked;
                ref<uint32_t>(answer) = 0;
                send(*sim::game().dialog(), {key, Note(sim::kDoYouTakeKey), answer});
                record(ref<uint32_t>(answer));
                record(ref<uint32_t>(0x56b154));
            }
            for (int i = 0; i < 40; ++i) {                  // through the whole list and around
                if (!sim::game().dialog()) open_it();
                send(*sim::game().dialog(), {i < 20 ? 309 : 303, Note(sim::kDoYouTakeKey), answer});
            }
        });
    for (const int count : {1, 5, 6, 9})
        script(std::format("towns {}", count), [=] { send_all(handler_of(Window::ChooseTown), [=] { method(0x4835c0, 11, words("Title"), words("Text"), to_guest(lines(count)), 0, 0); }); });
}
TEST_F(MenuCompare, Questions) {
    start("third-quarter.piz");
    script("questions", [] {
        for (const uint32_t with_state : {0u, 1u}) for (const int32_t no : {-1, 1, 12}) if (no != 1)
            send_all(handler_of(Window::ConfirmEndGame), [=] { method(0x482c40, 11, words("Title"), words("Question?"), no, 0, -1, with_state); });
    });
    script("letters", [] {
        sim::Game& g = sim::game();
        sim::List& buildings = g.played_city().buildings();
        int32_t restaurant = -1, headquarters = -1;
        for (int32_t i = 0; i < buildings.count; ++i) {
            auto& b = *buildings.at<sim::Building>(i);
            if (b.type() == sim::BuildingType::Restaurant && restaurant < 0) restaurant = i;
            if (b.type() == sim::BuildingType::Headquarters && headquarters < 0) headquarters = i;
        }
        record(uint32_t(restaurant));
        record(uint32_t(headquarters));
        guest::call(0x54aa10, {to_guest(&g.messages()), 0, 0, uint32_t(-1), uint32_t(-1), 0, words("A letter"), words("Its text")});
        const int32_t element = g.messages().all().at<sim::Message>(0)->element;
        auto& letter = *g.messages().all().at<sim::Message>(0);
        letter.kind = sim::MessageKind::General;
        for (const int32_t view : {-1, 1, 2, 3, 4, 5, 6}) for (const int32_t building : {-1, 0, restaurant, headquarters}) for (const int32_t yes : {1, 0}) {
            letter.values[0] = view;
            letter.values[1] = 3;
            letter.building = building;
            g.next_view() = 0;
            method(0x482c40, uint32_t(-1), words("Letter"), words("Text"), 1, 0, element, 1);
            send(*g.dialog(), {1072 + yes, Note::Button, 1});
            for (const int32_t v : {g.next_view(), g.page_number(1), g.page_number(2), g.page_number(4), int32_t(to_guest(g.shown_restaurant().get())), int32_t(to_guest(g.shown_building().get()))}) record(uint32_t(v));
        }
    });
}
TEST_F(MenuCompare, Tutorial) {
    start("fresh-berlin.piz");
    script("steps", [] {
        sim::Game& g = sim::game();
        int32_t& step = g.player(0)->tasks()->tutorial_step();
        step = 0;
        method(0x482f40, 1);
        for (const int32_t page : {1, 11}) for (int32_t s = 0; s < 10; ++s) {
            step = s;
            g.view() = 1;
            g.page_number(1) = page;
            if (!g.tutorial()) method(0x482f40, 1);
            send(*g.tutorial(), {1075, Note::Button, 1});
            for (const int32_t v : {step, g.next_view(), g.page_number(1), g.page_number(3), g.page_number(5), int32_t(to_guest(g.shown_building().get()))}) record(uint32_t(v));
        }
        step = 1;
        method(0x482f40, 1);
        gui::Window& w = *g.tutorial();
        for (const Event& e : notes_of(w)) if (e.id != 1075 || e.note != Note::Button) send(w, e);
    });
}
TEST_F(MenuCompare, Missions) {
    start("third-quarter.piz");
    script("offers", [] {
        sim::Game& g = sim::game();
        sim::Missions& m = *g.player(0)->missions();
        for (const uint8_t accepted : {0, 1}) send_all(handler_of(Window::MissionOffer), [=, &m] {
            m.level() = 1;
            m.mission() = sim::Mission(3);
            m.hours_left() = 30;
            m.reward() = sim::Reward(2);
            m.giver() = 4;
            m.accepted() = accepted;
            method(0x482930, 0);
        }, {{1072, Note::Button, 1}, {1073, Note::Button, 1}});
    });
}
TEST_F(MenuCompare, EndOfMission) {
    start("campaign-london.piz");
    script("ends", [] {
        sim::Game& g = sim::game();
        for (const uint8_t is_free : {0, 1}) for (const int32_t end : kGameEnds) {
            settings().free_game = is_free;
            const auto again = [=] { game_end() = end; };
            g.view() = 1;
            if (g.dialog()) method(0x482890);
            send_all(handler_of(Window::MissionNotFulfilled), [] { sim::game().dialog() = &open(Window::MissionNotFulfilled); }, {}, again);
            send_all(0x4c63f0, [] { open(Window::MissionNotFulfilled).handler = 0x4c63f0; }, {}, again);
            for (gui::Window* w; (w = find_event(handler_of(Window::MissionNotFulfilled)));) {
                g.dialog() = nullptr;
                call(0x526700, {to_guest(w)});
            }
            send_all(handler_of(Window::PleaseWaitWithProgress), [] { open(Window::PleaseWaitWithProgress); }, {}, again);
            gui::Window& failed = open(Window::MissionFailed);
            for (const Event& e : notes_of(failed)) {
                again();
                send(failed, e);
            }
            call(0x526700, {to_guest(&failed)});
        }
    });
}
TEST_F(MenuCompare, ComputerPlayers) {
    start("third-quarter.piz");
    script("status", [] {
        sim::Game& g = sim::game();
        g.dialog() = &open(Window::ComputerPlayerStatus);
        guest::call(0x4c5fc0, {to_guest(g.dialog().get())});
        const auto open_it = [] { method(0x482b30); };
        send_all(handler_of(Window::ComputerPlayerStatus), open_it);
        for (const double money : {-3000.5, 0.0, 9'999'999.0, 10'000'000.0, 5e8}) for (const int32_t button : {8023, 8024, 8022, 8016, 8017, 8017, 8017}) {
            if (!g.dialog()) open_it();
            g.company(g.player(state().shown_player)->company())->money() = money;
            if (button == 8022) guest::thiscall(0x52fbc0, to_guest(g.dialog().get()), {8022, words("12345.75")});
            send(*g.dialog(), {button, button == 8022 ? Note::Edit : Note::Button, 1});
            record(uint32_t(state().shown_player));
        }
    });
}

// ---- tabs --------------------------------------------------------------------------------------------------------------------------------
namespace {
struct TabWindow { Window kind; int32_t view; addr mark; std::vector<int32_t> pages; };
const TabWindow kTabWindows[] = {{Window::TownTabs, 1, 0x4cec60, {1, 2, 4, 5, 6, 7, 8, 10, 11}},
                                 {Window::HeadquartersTabs, 2, 0x4cefe0, {1, 2, 4, 5, 6, 7, 8, 9, 10, 11}},
                                 {Window::AdministrationTabs, 3, 0x4cf380, {1, 2, 4, 5, 6, 8, 9, 11, 12}},
                                 {Window::BranchTabs, 4, 0x4cf690, {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}},
                                 {Window::RivalTabs, 4, 0x4cfa20, {1, 2, 3, 4, 5, 6, 7, 8, 10}},
                                 {Window::StatisticsTabs, 6, 0x4d0040, {1, 2, 3, 4, 5, 6}},
                                 {Window::OptionTabs, 7, 0x4d01c0, {1, 2, 3, 4, 5}}};
sim::Building* first_of(sim::BuildingType type, bool own) {
    sim::Game& g = sim::game();
    sim::List& all = g.played_city().buildings();
    for (int32_t i = 0; i < all.count; ++i) if (auto* const b = all.at<sim::Building>(i); b->type() == type && (!own || b->company() == g.own_player_company())) return b;
    return nullptr;
}
// The user gets headquarters and a warehouse.
void build() {
    sim::Game& g = sim::game();
    sim::Company& own = *g.company(g.own_company());
    sim::City& city = g.played_city();
    const addr rivals = to_guest(g.rivals().get());
    if (!own.headquarters()) guest::thiscall(0x4fd0a0, rivals, {to_guest(&own), to_guest(&city), 5});
    auto& empty = ref<sim::List>(guest::thiscall(0x4d5c40, to_guest(&city)));
    if (!own.warehouses().count && empty.count) guest::thiscall(0x4f7710, rivals, {uint32_t(city.number()), empty.items[0], uint32_t(own.number()), 0, 1});
}
void change_state(int turn) {                               // one that the tabs depend on
    using sim::BuildingType;
    sim::Game& g = sim::game();
    const int32_t own = g.own_player_company();
    g.played_city().headquarters_level()[own] = turn % 7;
    g.company(own)->headquarters() = turn % 4 ? first_of(BuildingType::Headquarters, false) : nullptr;
    constexpr BuildingType kTypes[] = {BuildingType::Warehouse, BuildingType::Headquarters, BuildingType::Administration, BuildingType::Residence, BuildingType::Warehouse};
    g.shown_building() = turn % 6 == 5 ? nullptr : first_of(kTypes[turn % 6], turn % 6 == 0);
    if (sim::Building* const b = g.shown_building().get()) b->hours_of_work() = turn % 5 == 4 ? 7 : 0;
    g.subject() = turn % 3 ? 0 : 20;
    g.played_city().police_stations() = turn % 2;
}
} // namespace
TEST_F(MenuCompare, Tabs) {
    {
        start("third-quarter.piz");
        on_guest([] {
            build();
            sim::game().shown_restaurant() = sim::game().company(sim::game().own_company())->restaurants().at<sim::Restaurant>(0);
        });
        for (const TabWindow& t : kTabWindows) script(std::format("tabs {}", int(t.kind)), [&t] {
            sim::Game& g = sim::game();
            gui::Window& w = open(t.kind);
            for (int turn = 0; turn < 42; ++turn) {
                change_state(turn);
                if (sim::Restaurant* const r = g.shown_restaurant().get()) {
                    r->size() = turn % 3;
                    r->closed() = turn % 8 == 7;
                    r->pending_change() = turn % 9 == 8 ? 5 : 0;
                }
                for (const int32_t page : t.pages) {
                    g.view() = t.view;
                    g.page_number(t.view) = page;
                    fill(t.mark, w);
                    record_state(&w);
                    record(uint32_t(g.page_number(t.view)));
                    record(uint32_t(g.last_page_number(t.view)));
                }
            }
            if (t.mark == 0x4cfa20) {
                g.shown_restaurant() = nullptr;
                fill(t.mark, w);
                record_state(&w);
            }
        });
        script("tabs of the recipes", [] {
            sim::Game& g = sim::game();
            open(Window::PizzaEditor);
            gui::Window& main = *(g.main_window() = find(Window::PizzaEditor));
            gui::Window& w = open(Window::RecipeTabs);
            sim::Company& own = *g.company(g.own_company());
            for (int turn = 0; turn < 12; ++turn) for (const int32_t page : {1, 2, 3, 4, 5, 6, 7, 8, 10}) {
                own.contest_entry() = turn % 3 - 1;
                g.played_city().headquarters_level()[g.own_player_company()] = turn % 2;
                g.shown_recipe() = turn % 4 && own.recipes().count ? own.recipes().at<sim::Recipe>(0) : nullptr;
                g.view() = 5;
                g.page_number(5) = page;
                ref<uint8_t>(0x57ca2c) = 1;
                fill(0x4cfc80, w);
                record_state(&w);
                record_state(&main);
                record(ref<uint8_t>(0x57ca2c));
            }
        });
    }
}
TEST_F(MenuCompare, TabEvents) {
    start("third-quarter.piz");
    on_guest([] {
        build();
        sim::game().shown_restaurant() = sim::game().company(sim::game().own_company())->restaurants().at<sim::Restaurant>(0); });
    for (const TabWindow& t : kTabWindows) {
        if (t.kind == Window::StatisticsTabs) break;        // the events of the others are elsewhere
        script(std::format("events of tabs {}", int(t.kind)), [&t] {
            using sim::BuildingType;
            sim::Game& g = sim::game();
            for (const auto type : {BuildingType::Warehouse, BuildingType::Headquarters, BuildingType::Administration}) record(to_guest(first_of(type, type != BuildingType::Administration)));
            g.view() = t.view;
            g.page_number(t.view) = 1;
            g.tabs() = &open(t.kind);
            if (t.kind == Window::RivalTabs) for (int32_t c = 0; c < sim::kCompanies; ++c)
                if (sim::Company* const rival = g.company_or_none(c); rival && c != g.own_company() && rival->restaurants().count) g.shown_restaurant() = rival->restaurants().at<sim::Restaurant>(0);
            record(uint32_t(g.shown_restaurant()->company()));
            const BuildingType about = t.view == 1 ? BuildingType::Warehouse : t.view == 2 ? BuildingType::Headquarters : BuildingType::Administration;
            const auto before = [&] {
                g.subject() = 0;
                g.played_city().police_stations() = 1;
                if (!g.played_city().applicants().count) g.played_city().add_new_applicant(sim::Profession::Any);
                g.shown_building() = first_of(about, about != BuildingType::Administration);
                if (sim::Building* const b = g.shown_building().get()) b->hours_of_work() = 0;
                g.company(g.own_company())->headquarters() = first_of(BuildingType::Headquarters, false);
                g.played_city().headquarters_level()[g.own_player_company()] = 4;
            };
            gui::Window& w = *g.tabs();
            for (const Event& e : notes_of(w)) {
                if (e.note == Note::Button && e.value) {    // every tab from a page where it can be pressed
                    before();
                    g.page_number(t.view) = 99;
                    send(w, {t.view == 4 ? int32_t(sim::kRestaurantTabsHaveChanged) : int32_t(sim::kTabsHaveChanged), Note::Answer, 0});
                    if (t.view == 3) w.show(1027, true);    // once hidden it only comes back with a new window
                }
                if (cannot_be_reached(w, e)) continue;
                send(w, e);
                for (const int32_t v : {g.page_number(t.view), g.last_page_number(t.view), int32_t(to_guest(g.shown_building().get())), g.subject(), int32_t(bool(g.shown_person())), int32_t(bool(g.shown_furniture()))}) record(uint32_t(v));
            }
            for (const int32_t answer : {int32_t(sim::kTabsHaveChanged), int32_t(sim::kRestaurantTabsHaveChanged), 5}) send(w, {answer, Note::Answer, 0});
            if (t.view == 1) for (int32_t is_over = 0; is_over < 2; ++is_over) {    // the tutorial wants the page with the aims
                before();
                sim::Player::Tasks& tasks = *g.player(0)->tasks();
                tasks.is_over() = is_over;
                tasks.tutorial_step() = 9;
                if (!g.tutorial()) method(0x482f40, 1);
                send(w, {1025, Note::Button, 1});
                record(uint32_t(tasks.tutorial_step()));
                tasks.tutorial_step() = 3;
                send(w, {1025, Note::Button, 1});
            }
            if (t.view == 3) for (int problem = 0; problem < 2; ++problem) {        // nobody to employ, or nowhere
                before();
                (problem ? g.company(g.own_company())->restaurants() : g.played_city().applicants()).clear();
                send(w, {1027, Note::Button, 1});
            }
            if (t.view == 1) {                              // nothing to let
                sim::List& all = g.played_city().buildings();
                for (int32_t i = 0; i < all.count; ++i) if (auto& b = *all.at<sim::Building>(i); b.looks_like_empty_restaurant()) b.type() = BuildingType::Residence;
                send(w, {1026, Note::Button, 1});
                for (int32_t i = 0; i < all.count; ++i) if (auto& b = *all.at<sim::Building>(i); b.looks_like_empty_warehouse()) b.type() = BuildingType::Residence;
                send(w, {1026, Note::Button, 1});
                record(uint32_t(g.page_number(1)));
            }
        });
    }
}

// ---- results -------------------------------------------------------------------------------------------------------------------------------
TEST_F(MenuCompare, ResultCurves) {
    constexpr Window kind = Window::ResultCurves;
    {
        constexpr addr fill = 0x4c86f0;
        constexpr int32_t first = 1431;
        start("third-quarter.piz");
        const auto open_it = [] {
            gui::Window& w = open(kind);
            MenuCompare::fill(fill, w);
            sim::game().page() = &w;
        };
        script(std::format("results {}", int(kind)), [&] {
            record(uint32_t(sim::game().quarter()));
            for (int32_t subject = -1; subject < 8; ++subject) for (const int32_t end : kGameEnds) {
                ref<int32_t>(0x56b270) = subject;
                game_end() = end;
                open_it();
                write_down(find(kind));
                send(*find(kind), {gui::Window::kNoElement, Note::WindowHide, 0});
                method(0x482880);
            }
            const auto play = [=] {
                game_end() = 0;
                open_it();
            };
            send_all(handler_of(kind), play, {}, {}, true);
            press_end_buttons(kind, open_it, first, kEndsWithoutRecord);
        });
        script("end of a free game, curves", [&] { press_end_buttons(kind, open_it, first, kEndsWithRecord); }, kWithoutHeap);
        script(std::format("values {}", int(kind)), [&] {   // of every kind, in the last quarter; then nobody has done anything
            sim::Game& g = sim::game();
            const int32_t days = g.clock().days;
            for (const int32_t factor : {137, -1, 1, 0}) {
                g.clock().days = factor == -1 ? 0 : days;   // on the first day there is nothing to show
                for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const company = g.company_or_none(c))
                    for (int32_t i = 0; i < company->scores().count; ++i) for (size_t f = 0; f < sizeof(sim::Score) / 4; ++f)
                        reinterpret_cast<int32_t*>(company->scores().at<sim::Score>(i))[f] = int32_t(f + 1) * factor * (c + 1) * (i + 1);
                for (int32_t subject = -1; subject < 8; ++subject) {
                    ref<int32_t>(0x56b270) = subject;
                    open_it();
                    write_down(find(kind));
                    send(*find(kind), {gui::Window::kNoElement, Note::WindowHide, 0});
                    method(0x482880);
                }
            }
        });
    }
}
TEST_F(MenuCompare, ResultPoints) {
    start("third-quarter.piz");
    const Window kind = Window::ResultPoints;
    constexpr int32_t kFirstButton = 1443;
    const auto open_it = [=] {
        gui::Window& w = open(kind);
        MenuCompare::fill(0x4ca880, w);
        sim::game().page() = &w;
    };
    script("points", [&] {
        game_end() = 0;
        send_all(handler_of(kind), open_it, {}, {}, true);
        press_end_buttons(kind, open_it, kFirstButton, kEndsWithoutRecord);
    });
    script("end of a free game, points", [&] { press_end_buttons(kind, open_it, kFirstButton, kEndsWithRecord); }, kWithoutHeap);
    script("values", [&] {
        sim::Game& g = sim::game();
        for (const int32_t factor : {137, -1, 1, 0}) for (int32_t subject = -1; subject < 8; ++subject) {
            for (int32_t c = 0; c < sim::kCompanies; ++c) if (sim::Company* const company = g.company_or_none(c))
                for (int32_t i = 0; i < company->scores().count; ++i) for (size_t f = 0; f < sizeof(sim::Score) / 4; ++f)
                    reinterpret_cast<int32_t*>(company->scores().at<sim::Score>(i))[f] = f >= 47 && f < 54 ? factor : int32_t(f + 1) * factor * (c + 1) * (i + 1);
            ref<int32_t>(0x56b270) = subject;
            open_it();
            write_down(find(kind));
            send(*find(kind), {gui::Window::kNoElement, Note::WindowHide, 0});
            method(0x482880);
        }
    });
}

// ---- the main menu ---------------------------------------------------------------------------------------------------------------------------
TEST_F(MenuCompare, MainMenu) {
    start("fresh-berlin.piz");
    script("first page", [] {
        for (const int32_t page : {21, 25, 27}) {
            ref<int32_t>(0x57c5b8) = page;
            send_all(kMainMenuEvent, [] { open(kMainMenu); }, {}, [] { next_page() = 0; });
        }
    });
    for (const int32_t end : {0, 1, 2, 7}) script(std::format("briefing {}", end), [=] {
        for (int32_t mission = 0; mission < ref<sim::List>(0x57c590).count; ++mission) {
            settings().mission = mission;
            const auto open_it = [=] {
                game_end() = end;
                gui::Window& w = open(kBriefing);
                if (mission % 2) static_cast<gui::Text&>(*w.find(kBriefingText)).height = 60;    // the text does not fit
                fill(0x4cdac0, w);
            };
            open_it();
            write_down(find_event(kBriefingEvent));
            if (mission < 2) send_all(kBriefingEvent, open_it, {}, [] { sim::game().goes_on() = 1; });
            while (gui::Window* const w = find_event(kBriefingEvent)) call(0x526700, {to_guest(w)});
        }
    });
}
TEST_F(MenuCompare, Options) {
    start("fresh-berlin.piz");
    for (const int32_t detail : {-1, 2, 9}) for (const int32_t minutes : {1, 5, 120, 7}) script(std::format("options {} {}", detail, minutes), [=] {
        options_of_user().map_detail = detail;
        options_of_user().autosave_minutes = minutes;
        send_all(handler_of(Window::StartOptions), [] { fill(0x4c7d80, open(Window::StartOptions)); }, {{sim::kLeaveProgram, Note::Answer, 0}, {5, Note::Answer, 0}});
    });
}
TEST_F(MenuCompare, Character) {
    start("fresh-berlin.piz");
    for (const int variant : {0, 1, 2}) script(std::format("character {}", variant), [=] {
        sim::UserOptions& o = options_of_user();
        for (int32_t i = 0; i < 6; ++i) o.talents[i] = variant == 0 ? 0 : (i + variant) % 7 - 3;
        o.look = variant % 2;
        std::strcpy(o.player_name, variant ? "Somebody" : "");
        std::strcpy(o.company_name, variant ? "His company" : "");
        settings().free_game = uint8_t(variant % 2);
        const auto open_it = [] { fill(0x4c7110, open(Window::CharacterSelection)); };
        send_all(handler_of(Window::CharacterSelection), open_it);
        gui::Window& w = *find(Window::CharacterSelection);
        for (int turn = 0; turn < 9; ++turn) for (int32_t id = 1006; id <= 1017; ++id) send(w, {id, Note::Button, 1});
        for (int turn = 0; turn < 9; ++turn) for (int32_t id = 1006; id <= 1017; id += 2) send(w, {id, Note::Button, 1});
        for (int turn = 0; turn < 8; ++turn) for (int32_t id = 1018; id <= 1029; id += turn < 4 ? 2 : 1) send(w, {id, Note::Button, 1});
        for (const int32_t points : {-1, 0, 5}) {
            state().character.points_left = points;
            send(w, {1077, Note::Button, 1});
        }
    });
}
TEST_F(MenuCompare, FreeGame) {
    start("fresh-berlin.piz");
    std::filesystem::create_directories(dir / "daten");
    for (const char* const name : {"mine", "again"})
        std::ofstream(dir / std::format("daten/{}.ini", name)) << "Name Loose\nShort " << (name[0] == 'm' ? "loo" : "BER") << "\nLand Nowhere\n";
    const auto open_it = [] { fill(0x4cbcd0, open(Window::FreeGame)); };
    for (const int variant : {0, 1, 2}) script(std::format("free game {}", variant), [=] {
        seed(uint32_t(variant + 5));
        sim::UserOptions& o = options_of_user();
        o.has_missions = variant == 1;
        o.has_start_headquarters = variant;
        for (int32_t i = 0; i < 6; ++i) o.rival_takes_part[i] = variant == 2 ? 0 : i % 2;
        for (int32_t i = 0; i < 6; ++i) o.rival_talent[i] = i - 3;
        for (int32_t i = 0; i < 3; ++i) o.goals[i] = variant == 0 ? -1 : i * 7;
        o.play_time = std::array{1, 5, 11}[size_t(variant)];
        std::strcpy(o.city, std::array{"par", "LOO", "xxx"}[size_t(variant)]);
        for (int32_t i = 1; i < 6; ++i) {                   // some look like the user
            settings().companies[i].logo = i % 2 ? settings().companies[0].logo : i;
            settings().companies[i].colour = i % 3 ? i : settings().companies[0].colour;
        }
        open_it();
        write_down(find(Window::FreeGame));
        record(uint32_t(state().free_game.cities.count));
        send_all(handler_of(Window::FreeGame), open_it);
        gui::Window& w = *find(Window::FreeGame);
        const auto press = [&](int32_t id, int times, uint32_t value = 1) { for (int i = 0; i < times; ++i) send(w, {id, Note::Button, value}); };
        for (const int32_t id : {1018, 1019, 1073, 1019, 1019, 1074, 1074, 1018}) press(id, 8);
        for (int32_t c = 0; c < 6; ++c) for (const int32_t button : {2, 3, 4, 5}) if (c || button < 4) press(1100 + c * 8 + button, c == 1 ? 100 : 14);
        press(1151, 12);
        press(1153, 14);
        for (int32_t goal = 0; goal < 3; ++goal) {
            press(1154 + goal * 3, 50);
            press(1156 + goal * 3, 50);
        }
        for (const int32_t first : {-1, 5}) for (const int32_t third : {-1, 0, 43}) for (int32_t goal = 0; goal < 3; ++goal) {
            settings().goals[0] = first;
            settings().goals[1] = settings().goals[2] = third;
            send(w, {1155 + goal * 3, Note::Hover, help()});
        }
        for (int32_t c = 0; c < 5; ++c) press(1182 + c, 1, 0);
        press(1251, 1);
        press(1184, 1, 1);
        press(1187, 1, 1);
        press(1251, 1);
        press(1250, 1);
    });
    script("lists", [=] {
        seed(3);
        open_it();
        gui::Window& w = *find(Window::FreeGame);
        const addr list = handler_of(Window::MissionGoals);
        for (const int32_t button : {1152, 1155, 1158, 1161}) {
            send_all(list, [&] { guest::call(w.handler, {to_guest(&w), uint32_t(button), uint32_t(Note::Button), 1}); });
            for (const int32_t from : {0, 1, 5}) for (const int32_t line : {0, 1, 2, 7}) {
                if (!find_event(list)) guest::call(w.handler, {to_guest(&w), uint32_t(button), uint32_t(Note::Button), 1});
                const Event press{2000 + line, Note::Button, 1};
                gui::Window& goals = *find_event(list);
                if (cannot_be_reached(goals, press) || (from && cannot_be_reached(goals, {1122, Note::Slider, 0}))) continue;
                if (from) send(goals, {1122, Note::Slider, std::min(uint32_t(from) * 100, uint32_t(static_cast<gui::Slider&>(*goals.find(1122)).last))});
                send(goals, press);
                call(0x528190, {uint32_t(-5), 0});
                record(uint32_t(state().free_game.chosen));
                for (const int32_t answer : {(button - 1152) / 3, 4}) send(w, {sim::kCityChosen + answer, Note::Answer, 1});
                for (const int32_t g : settings().goals) record(uint32_t(g));
            }
            if (find_event(list)) send(w, {1250, Note::Button, 1});
        }
        guest::call(w.handler, {to_guest(&w), 1152, uint32_t(Note::Button), 1});
        send(w, {1251, Note::Button, 1});
    });
}
TEST_F(MenuCompare, Records) {
    start("fresh-berlin.piz");
    script("records", [] {
        const addr r = guest::alloc(sizeof(sim::Records));
        for (const char* const name : {"ber.hi", "nobody.hi"}) {
            record(guest::call(0x4cb950, {text(name), r}));
            for (int i = 0; i < 51; ++i) ref<uint32_t>(r + uint32_t(i) * 4) = uint32_t(i) * 0x1010101;
            record(guest::call(0x4cba60, {text(name), r}));
            std::memset(guest::ptr(r), 0, sizeof(sim::Records));
            record(guest::call(0x4cb950, {text(name), r}));
        }
    });
    // The names and points of the best, after the user was entered.
    const auto enter = [](int32_t first, int32_t second, int32_t third) {
        const int32_t mine = points_of_user();
        write_records(mine + first, mine + second, mine + third);
        method(0x48e270);
        const addr r = guest::alloc(sizeof(sim::Records));
        record(guest::call(0x4cb950, {record_name(), r}));
        for (uint32_t i = 0; i < sizeof(sim::Records); i += 4) record(ref<uint32_t>(r + i));
    };
    script("user enters the records", [&] {
        enter(-1, -2, -3);                                  // the first
        enter(-1, 5, 9);
        enter(3, 2, -1);                                    // the third
        enter(3, 0, -1);
        enter(3, 2, 0);                                     // not at all
        enter(3, 2, 1);
        enter(0, 0, 0);
    }, kWithoutHeap);
    script("player is kept", [] {
        sim::Game& g = sim::game();
        for (uint32_t turn = 0; turn < 3; ++turn) {
            sim::Player& p = *g.company(g.own_company())->leader();
            for (uint32_t i = 0x2c; i < 0x84; i += 4) p.field<uint32_t>(i) = turn * 1000 + i;
            p.record()->hours() = int32_t(turn) * 77;
            g.clock().hour = uint8_t(turn * 11);
            g.clock().shown_quarter = uint8_t(turn);
            g.clock().year = uint16_t(1999 + turn);
            method(0x48e0b0);
            for (addr a = 0x57c1f8; a < 0x57c254; a += 4) record(ref<uint32_t>(a));
        }
    });
}
// What the original cannot do: the user becomes the second, and there are no records of the city yet. With points this is the same crash.
TEST_F(MenuCompare, RecordsThatTheOriginalCrashesOn) {
    start("third-quarter.piz");
    on_guest([] {
        const int32_t mine = points_of_user();
        ASSERT_GT(mine, 10);
        const addr r = guest::alloc(sizeof(sim::Records));
        const auto& records = ref<sim::Records>(r);
        const std::string user = sim::game().company(sim::game().own_company())->leader()->name();
        const auto original_crashes = [] {
            const NoStep now;
            const Comparison c = compare([] { method(0x48e270); return 0u; }, [] { return 0u; });
            EXPECT_EQ(c.outcome, Comparison::Outcome::OriginalFailed) << c;
            std::cout << c << "\n";
        };
        const auto enter = [&] {
            sim::enter_record(sim::game());
            std::memset(guest::ptr(r), 0, sizeof records);
            ASSERT_TRUE(guest::call(0x4cb950, {record_name(), r}));
        };
        std::strcpy(const_cast<char*>(sim::game().played_city().short_name()), "xyz");     // nobody has played there
        ASSERT_FALSE(guest::call(0x4cb950, {record_name(), r}));
        original_crashes();
        enter();
        EXPECT_EQ(records.places[0].name, user);
        for (int i = 0; i < 3; ++i) EXPECT_EQ(records.places[i].points, mine / (i == 0 ? 1 : i == 1 ? 5 : 10));
        EXPECT_NE(std::string(records.places[1].name), "");
        EXPECT_NE(std::string(records.places[2].name), "");

        write_records(mine + 1, mine - 1, mine - 2);
        original_crashes();
        enter();
        EXPECT_STREQ(records.places[0].name, "The first of them");
        EXPECT_EQ(records.places[1].name, user);
        EXPECT_STREQ(records.places[2].name, "Second");
        EXPECT_EQ(records.places[0].points, mine + 1);
        EXPECT_EQ(records.places[1].points, mine);
        EXPECT_EQ(records.places[2].points, mine - 1);
    });
}
TEST_F(MenuCompare, SavedGames) {
    start("fresh-berlin.piz");
    for (const int count : {0, 1, 2, 13, 14, 19, 20, 24}) {
        save_games(count);
        const auto last_line = [count](int rows) { return uint32_t(std::max(count - rows, 0) * 100); };
        script(std::format("in the menu, {}", count), [=] {
            replace(0x54f613, [](guest::Call& c) { record(c.args[0]); c.r.eax = 0; }, 0);  // deleting
            const auto open_it = [] { fill(0x4cded0, open(Window::StartLoadGame)); };
            open_it();
            write_down(find(Window::StartLoadGame));
            send_all(handler_of(Window::StartLoadGame), open_it, {{0, Note(sim::kDeleteGame), 0}, {1, Note(sim::kDeleteGame), 0}, {1122, Note::Slider, last_line(13)}, {1122, Note::SliderChanged, last_line(13)}});
            gui::Window& w = *find(Window::StartLoadGame);
            for (int32_t row = 0; row < 2; ++row) for (int32_t yes = 0; yes < 2; ++yes) {
                if (cannot_be_reached(w, {1092 + row, Note::RightButtonDown, 0})) continue;
                send(w, {1092 + row, Note::RightButtonDown, 0});
                gui::Window* const question = find_event(0x4ce2b0);
                record(question != nullptr);
                if (!question) continue;
                record_state(question);
                send(*question, {1068, Note::Button, 1});
                send(*question, {1072 + yes, Note::Button, 1});
            }
            call(0x526700, {to_guest(&w)});
            record(to_guest(state().games.get()));
        });
        script(std::format("in the game, {}", count), [=] {
            const auto open_it = [] { fill(0x4ce450, open(Window::LoadGameScreen)); };
            open_it();
            write_down(find(Window::LoadGameScreen));
            send_all(handler_of(Window::LoadGameScreen), open_it, {{1122, Note::Slider, last_line(19)}, {1122, Note::SliderChanged, last_line(19)}});
            record(uint32_t(sim::game().next_view()));
            call(0x526700, {to_guest(find(Window::LoadGameScreen))});
        });
    }
}
} // namespace pc2::live
