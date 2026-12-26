#pragma once
// Plays like a user: looks at the windows that are open and presses what is in them, with the mouse and the keys. It reads the game's
// memory but changes it only where a function says so. For native code only; MainThread also works with the original's.
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <functional>
#include <mutex>
#include <new>
#include <random>
#include <stdexcept>
#include <string>
#include <vector>
#include "live_game.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/goals.h"
#include "sim/gui_menu.h"
#include "sim/gui_slider.h"
#include "sim/gui_window.h"
#include "sim/person.h"
#include "sim/player.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/settings.h"

namespace pc2::live {
using sim::Building;
using sim::BuildingType;
using sim::Company;
using sim::Person;
using sim::Restaurant;
namespace gui = sim::gui;

struct GameEnded : std::runtime_error { using std::runtime_error::runtime_error; };
struct Stuck : std::runtime_error { using std::runtime_error::runtime_error; };

// Work for the thread that serves the windows, between two pictures.
class MainThread {
    static inline std::mutex mutex_;
    static inline std::condition_variable done_;
    static inline const std::function<void()>* work_ = nullptr;
    static inline uint64_t passes_ = 0, presses_ = 0;
    static inline guest::addr draw_ = 0, input_ = 0, load_ = 0;
    static inline bool loads_ = false;                          // only this thread asks: the bar is drawn while the game is only partly there
    static void on_load(guest::Call& c) {
        loads_ = true;
        c.r.eax = guest::call(load_, {c.args[0]});
        loads_ = false;
    }
    static void on_draw(guest::Call& c) {
        if (loads_) {
            c.r.eax = guest::thiscall(draw_, c.r.ecx);
            return;
        }
        if (each_pass) each_pass();
        const std::function<void()>* work;
        {
            std::lock_guard l(mutex_);
            work = work_;
        }
        if (work) (*work)();                                    // without the lock: a crash keeps this thread for ever
        {
            std::lock_guard l(mutex_);
            if (work) work_ = nullptr;
            ++passes_;
        }
        done_.notify_all();
        c.r.eax = guest::thiscall(draw_, c.r.ecx);
    }
    static void on_input(guest::Call& c) {
        const uint32_t message = c.args[0];
        c.r.eax = guest::thiscall(input_, c.r.ecx, {c.args[0], c.args[1], c.args[2]});
        if (message == uint32_t(gui::InputMessage::kLeftUp) || message == uint32_t(gui::InputMessage::kRightUp) || message == uint32_t(gui::InputMessage::kKeyDown)) ++presses_;
    }
    template <class F> static void wait(std::unique_lock<std::mutex>& l, F ready) {
        constexpr int kPatience = 120;                          // seconds; the start of a game counts as one pass
        for (int i = 0; !done_.wait_for(l, std::chrono::seconds(1), ready); ++i) {
            if (guest::has_exited()) { work_ = nullptr; throw GameEnded("the program ended"); }
            if (i == kPatience) { work_ = nullptr; throw Stuck("the thread of the windows does not answer"); }
        }
    }
public:
    static inline std::function<void()> each_pass;              // set it before install()
    static void install() {
        draw_ = guest::hook(0x526100, "work for the main thread", on_draw, 0);
        input_ = guest::hook(0x525fd0, "count input", on_input, 12);
        load_ = guest::hook(0x4a0b80, "loading", on_load, 0);
    }
    static void run(const std::function<void()>& work) {
        std::unique_lock l(mutex_);
        work_ = &work;
        wait(l, [] { return !work_; });
    }
    template <class F> static auto get(F f) {
        decltype(f()) result{};
        run([&] { result = f(); });
        return result;
    }
    static void passes(int n) {
        std::unique_lock l(mutex_);
        const uint64_t end = passes_ + uint64_t(n);
        wait(l, [&] { return passes_ >= end; });
    }
    // In a copy of the process that this thread has made while it worked: the loops of the game must not begin the same work again.
    static void begin_copy() {
        new (&mutex_) std::mutex;                               // another thread may have held it at that moment
        work_ = nullptr;
    }
    static uint64_t presses() { std::lock_guard l(mutex_); return presses_; }
};

inline gui::MenuSystem& menus() { return ref<gui::MenuSystem>(ref<guest::addr>(game::kMenu)); }
inline sim::Game* running_game() { return guest::ptr<sim::Game>(ref<guest::addr>(game::kGame)); }
inline sim::GameSettings& settings_of_game() { return ref<sim::GameSettings>(0x57bb20); }
inline sim::List& campaign_cities() { return ref<sim::List>(0x57c590); }
inline sim::MenuPage& next_menu_page() { return ref<sim::MenuPage>(0x56386c); }
constexpr int32_t kResults = 9;                                 // this view and those after it have no map
enum FullView : int32_t { kPoints = 10, kCurves = 11, kFailed = 12, kBriefing = 22, kLoading = 25 };

class User {
public:
    std::mt19937 dice;
    uint64_t presses = 0, refused = 0;                          // refused: the mouse did not reach what was asked for
    bool talks = std::getenv("PC2_USER_TALKS");                 // says what he does
    explicit User(uint32_t seed) : dice(seed) {}

    int draw(int low, int high) { return std::uniform_int_distribution(low, high)(dice); }
    bool chance(int percent) { return draw(1, 100) <= percent; }
    template <class... A> void say(const char* format, A... a) { if (talks) { std::fprintf(stderr, "user: "); std::fprintf(stderr, format, a...); std::fputc('\n', stderr); } }

    // ---- what is there to press ------------------------------------------------------------------------------------------------
    struct Thing { uint32_t window; int32_t number, id; gui::Kind kind; sim::Rect area; };      // on the screen
    // Of the visible windows, from the front to the back. A thing that another window hides is not in the list.
    static std::vector<Thing> things() {
        return MainThread::get([] {
            std::vector<Thing> all;
            const gui::MenuSystem& m = menus();
            std::vector<const gui::Window*> in_front;
            const auto covers = [](const gui::Window* w, const sim::Point& p) { // the edges of many windows can be seen through
                bool is_solid = false;
                return w->contains(p) && (w->element_at(p, is_solid) || is_solid);
            };
            for (int32_t i = m.count - 1; i >= 0; --i) {
                const gui::Window* const w = m.windows[i].get();
                if (!w || !w->shown || (m.modal && m.modal.get() != w)) continue;
                for (int32_t n = w->count - 1; n >= 0; --n) {
                    const gui::Element* const e = w->in_order[n].element.get();
                    if (!e || !e->visible || e->locked || !e->feels_mouse) continue;
                    const sim::Rect a{e->area.left + w->inside.left, e->area.top + w->inside.top, e->area.right + w->inside.left, e->area.bottom + w->inside.top};
                    const sim::Point middle{(a.left + a.right) / 2, (a.top + a.bottom) / 2};
                    if (middle.x < 0 || middle.y < 0 || middle.x >= 800 || middle.y >= 600) continue;
                    if (std::ranges::any_of(in_front, [&](const gui::Window* f) { return covers(f, middle); })) continue;
                    all.push_back({sim::address_of(w), w->number, e->id, e->kind, a});
                }
                in_front.push_back(w);
            }
            return all;
        });
    }
    static uint32_t page() { return MainThread::get([] { sim::Game* const g = running_game(); return g ? sim::address_of(g->page().get()) : 0; }); }
    static uint32_t dialog() { return MainThread::get([] { sim::Game* const g = running_game(); return g ? sim::address_of(g->dialog().get()) : 0; }); }
    static uint32_t tabs() { return MainThread::get([] { sim::Game* const g = running_game(); return g ? sim::address_of(g->tabs().get()) : 0; }); }
    static int32_t view() { return MainThread::get([] { sim::Game* const g = running_game(); return g ? g->view() : 0; }); }

    // ---- mouse and keys ---------------------------------------------------------------------------------------------------------------
    void click(int x, int y, win32::Button b = win32::Button::Left) {
        const uint64_t before = MainThread::presses();
        win32::post_mouse_move(x, y);
        win32::post_mouse_button(b, true, x, y);
        win32::post_mouse_button(b, false, x, y);
        settle(before);
    }
    void drag(int x0, int y0, int x1, int y1, win32::Button b = win32::Button::Left) {
        const uint64_t before = MainThread::presses();
        win32::post_mouse_move(x0, y0);
        win32::post_mouse_button(b, true, x0, y0);
        for (int i = 1; i <= 4; ++i) { win32::post_mouse_move(x0 + (x1 - x0) * i / 4, y0 + (y1 - y0) * i / 4); MainThread::passes(1); }
        win32::post_mouse_button(b, false, x1, y1);
        settle(before);
    }
    void key(const char* name) {
        const auto k = app::from_name(name);
        const uint64_t before = MainThread::presses();
        win32::post_key(k->vk, k->scan, k->extended, true, false);
        win32::post_key(k->vk, k->scan, k->extended, false, false);
        settle(before);
    }
    void type(std::string_view text) {
        for (const char c : text) { win32::post_text({&c, 1}); MainThread::passes(2); }
    }
    void press(const Thing& t) {
        ++presses;
        say("window %d, element %d, kind %d", t.number, t.id, int(t.kind));
        const sim::Rect& a = t.area;
        const auto inside = [&](int low, int high) { return high - low < 4 ? (low + high) / 2 : draw(low + (high - low) / 4, high - (high - low) / 4); };
        switch (t.kind) {
        case gui::Kind::Slider: drag(inside(a.left, a.right), inside(a.top, a.bottom), draw(a.left, std::max(a.left, a.right - 1)), draw(a.top, std::max(a.top, a.bottom - 1))); break;
        case gui::Kind::Input:
            click((a.left + a.right) / 2, (a.top + a.bottom) / 2);
            type("Test" + std::to_string(draw(1, 9)));
            break;
        default: click(inside(a.left, a.right), inside(a.top, a.bottom), chance(4) ? win32::Button::Right : win32::Button::Left); break;
        }
    }
    // Of the window, or of any one. False: it is not there, or cannot be pressed now.
    bool press(int32_t id, uint32_t window = 0) {
        for (const Thing& t : things()) if (t.id == id && (!window || t.window == window)) {
            ++presses;
            say("window %d, element %d", t.number, t.id);
            click((t.area.left + t.area.right) / 2, (t.area.top + t.area.bottom) / 2);
            return true;
        }
        ++refused;
        if (talks) {
            say("cannot press element %d of window %x", id, window);
            MainThread::run([&] {
                for (int32_t i = menus().count - 1; i >= 0; --i) if (const gui::Window* const w = menus().windows[i].get()) {
                    say("  window %d (%x) shown %d at %d %d %d %d", w->number, sim::address_of(w), w->shown, w->area.left, w->area.top, w->area.right, w->area.bottom);
                    if (sim::address_of(w) == window) for (int32_t n = 0; n < w->count; ++n) { const auto& e = *w->in_order[n].element; if (e.id == id) say("    visible %d, locked %d, feels %d", e.visible, e.locked, e.feels_mouse); }
                }
            });
            for (const Thing& t : things()) say("  there is %d in %d (%x) at %d %d", t.id, t.number, t.window, (t.area.left + t.area.right) / 2, (t.area.top + t.area.bottom) / 2);
        }
        return false;
    }
    bool press_in_page(int32_t id) { const uint32_t p = page(); return p && press(id, p); }

    // ---- dialogs ------------------------------------------------------------------------------------------------------------------------
    enum Known : int32_t { kOk = 1070, kNo = 1072, kYes = 1073, kDone = 1077, kCancel = 1076, kCloseList = 1091, kFirstLine = 1092, kLines = 13, kAlsoOk = 1016 };
    // Answers whatever asks, and what comes after it. yes: agrees; otherwise he refuses.
    void answer(bool yes) {
        for (int i = 0; i < 8; ++i) {
            const uint32_t d = dialog();
            if (!d) return;
            const auto all = things();
            const auto has = [&](int32_t id) { return std::ranges::any_of(all, [&](const Thing& t) { return t.window == d && t.id == id; }); };
            if (has(kFirstLine) && yes) {                       // a list
                int lines = 0;
                while (lines < kLines && has(kFirstLine + lines)) ++lines;
                press(kFirstLine + draw(0, lines - 1), d);
            } else if (has(kDone)) {                            // a name
                if (yes) type("N" + std::to_string(draw(1, 999)));
                press(yes ? kDone : kCancel, d);
            } else if (has(kYes)) press(yes ? kYes : kNo, d);
            else if (has(kCloseList)) press(kCloseList, d);
            else if (has(kOk)) press(kOk, d);
            else if (has(kAlsoOk)) press(kAlsoOk, d);
            else if (const auto any = std::ranges::find(all, d, &Thing::window); any != all.end()) press(*any);
            else return;
        }
    }

    // ---- where to look ---------------------------------------------------------------------------------------------------------------------
    bool go(int32_t to) {
        answer(false);
        if (view() == to) return true;
        MainThread::run([&] { if (sim::Game* const g = running_game(); g && g->view() < kResults) guest::thiscall(0x4850a0, sim::address_of(g), {uint32_t(to), 0}); });
        return wait([&] { sim::Game* const g = running_game(); return g && g->view() == to && !g->next_view(); }, 200);
    }
    bool open_tab(int32_t id) {
        constexpr int32_t kBuildPage = 3, kCancelBuilding = 1079;                                       // this page has no tabs beside it
        if (MainThread::get([] { sim::Game* const g = running_game(); return g && g->view() == sim::Game::CityView && g->page_number(sim::Game::CityView) == kBuildPage; })) press_in_page(kCancelBuilding);
        const uint32_t t = tabs();
        const bool is_open = t && MainThread::get([&] { gui::Window& w = ref<gui::Window>(t); return w.count > 0 && is_down(w, id); });
        return is_open || (t && press(id, t));
    }
    // As if he had clicked it in the city.
    bool look_at(Building& b) { return look(&b, nullptr); }
    bool look_at(Person& p) { return look(nullptr, &p); }
    bool enter(int32_t company, int32_t position) {
        const bool is_there = MainThread::get([&] {
            sim::Game* const g = running_game();
            Company* const c = g ? g->company_or_none(company) : nullptr;
            Restaurant* const r = c ? c->restaurants().at<Restaurant>(position) : nullptr;
            if (r) {                                            // as a click on its sign in the small map does it
                g->shown_restaurant() = r;
                g->page_number(sim::Game::RestaurantView) = 1;
                guest::thiscall(0x4850a0, sim::address_of(g), {uint32_t(sim::Game::RestaurantView), 0});
            }
            return r != nullptr;
        });
        return is_there && wait([] { sim::Game* const g = running_game(); return g && !g->next_view() && g->view() == sim::Game::RestaurantView; }, 200);
    }

    // Looks again after every picture of the game.
    static bool wait(const std::function<bool()>& done, int pictures) {
        for (int i = 0; i < pictures; ++i) if (MainThread::get(done)) return true;
        return false;
    }
private:
    static bool is_down(const gui::Window& w, int32_t id) {     // a tab that is pressed is locked
        for (int32_t i = 0; i < w.count; ++i) if (const auto& e = w.in_order[i]; e.id == id) return e.element->visible && e.element->locked;
        return false;
    }
    bool look(Building* b, Person* p) {
        if (!go(sim::Game::CityView)) return false;
        MainThread::run([&] {
            sim::Game* const g = running_game();
            if (!g || g->view() != sim::Game::CityView) return;
            if (p) guest::thiscall(0x48bdd0, sim::address_of(g), {sim::address_of(p)});
            else guest::call(0x4a9320, {sim::address_of(b), 0});
        });
        return page() != 0;
    }
    // Until the game has seen the last button and has drawn what came of it.
    static void settle(uint64_t before) {
        for (int i = 0; i < 100 && MainThread::presses() == before; ++i) MainThread::passes(1);
        MainThread::passes(2);
        wait([] { sim::Game* const g = running_game(); return !g || !g->next_view(); }, 200);
    }
};
} // namespace pc2::live
