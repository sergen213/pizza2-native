// The start of the program, its settings, how a game is made, and what the game does when the window system tells it something: compare_events.cpp
// has those events that change pages.
#include "drawing_objects.h"
#include "installed.h"
#include "installer/installer.h"
#include "memory_screen.h"
#include "sound_recorder.h"
#include <algorithm>
#include <array>
#include <fstream>
#include "port/drawing.h"
#include "port/recipes.h"
#include "port/rivals.h"
#include "port/screen_parts.h"
#include "port/screen.h"
#include "port/start.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game_start.h"
#include "sim/gui_cursor.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/names.h"
#include "sim/portraits.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/surface.h"
#include "win32/internal.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::Call, guest::call, guest::ptr, guest::ref, guest::thiscall, guest::to_guest;
using sim::gui::Note;
constexpr addr kMenu = 0x57c5e0, kGame = 0x57c670, kSound = 0x57ba0c, kSettings = 0x57bb20;
uint32_t u(int32_t v) { return uint32_t(v); }

struct Files : DrawingCompare { using DrawingCompare::other_file_access; };
class StartCompare : public Compare {
protected:
    static inline addr buffer;
    // Static variables of functions: the native ones are elsewhere, or were only written.
    static constexpr std::pair<addr, uint32_t> kStatics[] = {{0x574314, 4}, {0x584178, 4}, {0x573ddc, 4}, {0x5841f4, 4}, {0x5841d8, 8}, {0x5841e8, 8}, {0x584508, 4},
                                                               {0x57c5fc, 4}, {0x57df98, 0x14}, {0x580ac8, 8}};   // the last one: eight places of a day plan while it is made
    static inline const std::vector<InnerFunction> kWindowMakers{{0x531850, 0x10, 6}, {0x531910, 8, 7}};  // leave fields as they are
    static sim::Point& point(int32_t x, int32_t y) { return ref<sim::Point>(buffer) = {x, y}; }

    // Functions that belong to others only write down that they were called.
    template <addr F, int N> static void note(Call& c) {
        g_record.add("call", F, 0);
        for (int i = 0; i < N; ++i) g_record.add("with", c.args[i], u(i));
        c.r.eax = 0;
    }
    template <addr F, int N, bool pops = true> static void silence() { replace(F, note<F, N>, pops ? N * 4 : 0); }
    static void prepare() {
        buffer = guest::alloc(0x200);
        original_engine();
        skip_test_sprite();
        replace(0x5243c0, [](Call&) {}, 0);                         // the picture needs the thread of the window
        replace(0x523e20, [](Call& c) { c.r.eax = 1; }, 0);
        replace(0x542b50, [](Call& c) { g_record.add("open"); ref<addr>(c.args[2]) = original_engine(); c.r.eax = 0; }, 0);
    }
    // Only the functions of this part. They call native functions of others directly, which then need their surroundings.
    static void install() {
        port::set_system_ports();
        port::connect_screen_parts();
        port::connect_screen();
        port::install_rivals_ports();
        sim::set_drawing_ports(port::drawing_ports());
        install_all(port::start_functions());
        port::connect_start();
        sim::set_sound_ports(g_ports);
    }
    void expect_same(const Installed& native, const std::string& what, const std::function<void()>& run, CompareOptions o = {}) {
        for (const auto& i : kStatics) o.ignore.push_back(i);
        if (const addr sound = ref<addr>(kSound)) o.ignore.emplace_back(sound + 8, 4);   // the original has an address there, the native code a number
        const auto files = {dir / "first.txt", dir / "second.txt"};
        const pid_t parent = getpid();
        const Comparison c = native.compare([&, parent] {
            if (ref<addr>(kSound)) ref<sim::Sound>(ref<addr>(kSound)).device() = original_engine();
            run();
            const bool second = ref<uint8_t>(0x4058d0) == 0xe9;
            if (getpid() != parent) std::ofstream(*(files.begin() + second)) << g_record.text;
            return g_record.hash.value();
        }, o);
        std::ifstream a(*files.begin()), b(*(files.begin() + 1));
        std::string x, y;
        size_t line = 0;
        while (std::getline(a, x)) { if (++line; !std::getline(b, y) || x != y) break; x = y = ""; }
        EXPECT_LT(c.unset_fields, 200u) << "too much is unset to prove anything";
        EXPECT_TRUE(c) << what << ": " << c << "\n line " << line << ": original '" << x << "' native '" << y << "'";
        lines += line;
    }
    size_t lines = 0;                                               // of the original's records
    static sim::Game& running() { return sim::game(); }
    static void event(uint32_t window, uint32_t id, uint32_t note, uint32_t value) { call(0x4058d0, {window, id, note, value}); }
};
} // namespace

// ---- in the main menu ------------------------------------------------------------------------------------------------------
TEST_F(StartCompare, DefaultSettings) {
    on_guest([&] {
        prepare();
        const Installed native(install);
        for (uint32_t s = 1; s <= 25; ++s) expect_same(native, "seed " + std::to_string(s), [s] { seed(s * 7919); call(0x4050e0); });
    });
}
TEST_F(StartCompare, Options) {
    on_guest([&] {
        prepare();
        const Installed native(install);
        const auto spoil = [] {                                     // every field has to be set, or read
            std::memset(ptr(0x57b8a8), 0x77, 0x164);
            std::memset(ptr(0x575090), 0x77, 16);
        };
        for (uint32_t s = 1; s <= 20; ++s)
            expect_same(native, "for the first time", [&, s] { win32::g_options.registry_file = "/nonexistent/none"; seed(s); spoil(); call(0x406a90); });
        for (uint32_t s = 1; s <= 5; ++s)
            expect_same(native, "written and read", [&, s] {
                seed(s);
                for (uint32_t i = 0; i < 0x164; ++i) ref<uint8_t>(0x57b8a8 + i) = uint8_t(i * s);
                for (uint32_t i = 0; i < 16; ++i) ref<uint8_t>(0x575090 + i) = uint8_t(i ^ s);
                call(0x406cd0);
                spoil();
                call(0x406a90);
                g_record.hash.add_bytes(ptr(0x57b8a8), 0x164);
                g_record.hash.add_bytes(ptr(0x575090), 16);
            }, {.ignore = {{0x585798, 8}, {0x10000000, 0x10000000}}});   // the original read them into memory of its own first
    });
}
TEST_F(StartCompare, Archives) {
    on_guest([&] {
        prepare();
        const Installed native(install);
        const auto run = [] { call(0x404500); };
        CompareOptions o;
        o.unset.emplace();
        expect_same(native, "archives", run, o);
    });
}
TEST_F(StartCompare, LoadingWindow) {
    on_guest([&] {
        prepare();
        std::ranges::generate(MemoryScreen::use(replace).pixels(), [v = 0u]() mutable { return uint16_t(v += 977); });
        const Installed native(install);
        for (const uint32_t grey : {0u, 1u}) {
            const auto run = [grey] {
                call(0x406910, {grey});
                auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
                g_record.add("windows", u(menu.count), menu.modal.value == ref<uint32_t>(0x57c5f4));
                call(0x406a60);
                g_record.add("windows", u(menu.count), menu.modal.value);
            };
            CompareOptions o;
            ignore_file_access(o);
            o.unset = kWindowMakers;
            expect_same(native, grey ? "grey" : "plain", run, o);
        }
        expect_same(native, "closed", [] { ref<addr>(0x57c5f0) = 0; call(0x4052a0); ref<addr>(0x57c5f0) = ref<sim::gui::MenuSystem>(ref<addr>(kMenu)).windows[0].value; call(0x4052a0); });
    });
}
// ---- the loops -------------------------------------------------------------------------------------------------------------
// One message of the window is taken in every pass of a loop, so the functions behind a queue of messages can lead a loop.
class LoopCompare : public StartCompare {
protected:
    static inline void (*in_pass)(uint32_t pass);
    static inline addr scratch_text;
    static void queue_message() {
        auto& m = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
        m.input_first = 0;
        m.input_end = 1;
    }
    static void prepare_loop(void (*what)(uint32_t pass)) {
        prepare();
        in_pass = what;
        replace(0x525fd0, [](Call&) {
            static uint32_t pass;
            queue_message();
            in_pass(pass++);
        }, 12);
    }
    // Writes down that a function is called, and calls it.
    template <addr F, int N, uint32_t arg_bytes, uint32_t prologue_bytes> static void watch() {
        static addr original;
        original = guest::hook(F, "watched", [](Call& c) {
            g_record.add("step", F, N > 0 ? c.args[0] : 0);
            if constexpr (N == 0) c.r.eax = thiscall(original, c.r.ecx);
            else c.r.eax = thiscall(original, c.r.ecx, {c.args[0]});
        }, arg_bytes, prologue_bytes);
    }
    static void end_program() { call(ref<addr>(0x55c094), {ref<uint32_t>(0x57c0d8)}); }     // SetEvent
    // An object of which the test needs no more than that it is deleted.
    static addr stand_in(uint32_t name) {
        static const addr deletes = guest::make_thunk("delete", [](Call& c) { g_record.add("delete", ref<uint32_t>(c.r.ecx + 4), c.args[0]); c.r.eax = c.r.ecx; }, 4);
        const addr object = guest::alloc(12);
        ref<addr>(object) = object + 8;
        ref<uint32_t>(object + 4) = name;
        ref<addr>(object + 8) = deletes;
        return object;
    }
};
namespace {
// Only in the two copies. The thread calls timeGetTime after releasing the main thread, and once earlier for sound.
// Give those calls distinct times so the first seed cannot stand in for the second.
struct WindowProbe final : live::Host {
    enum class Stop { AlreadyOpen, EndFlag, Quit };
    static constexpr addr kRunWindow = 0x4047b0, kTime = 0x55c294, kWait = 0x55c1d4;
    static constexpr uint32_t kReadyTime = 912345, kHourglass = 0x7f02;
    Stop stop;
    bool sent = false, received = false;
    static uint32_t window_time() {
        auto& probe = static_cast<WindowProbe&>(*win32::g_host);
        const auto& s = sim::program();
        if (!s.window_is_ready) return 1234;
        if (!probe.sent) {
            probe.sent = true;
            g_record.add("ready", s.window, s.window_thread);
            g_record.add("sound", s.sound->opened(), s.sound->on());
            g_record.add("display", s.display->width(), s.display->height());
            g_record.add("window", s.display->window(), s.menu->system_window);
            g_record.add("menu", s.menu->handler, s.menu->sound_function);
            using P = sim::Portraits;
            for (const auto part : {P::Head, P::Eyes, P::Hair, P::Mouth})
                g_record.add("portraits", u(s.portraits->pictures(part, false).live), u(s.portraits->pictures(part, true).live));

            // The new window now owns the queue. Discard anything inherited from the main menu.
            win32::Message old;
            while (win32::take_message(old, 0)) {}
            win32::post_key(0x70, 0x3b, false, true, false);    // F1, translated by the window procedure
            win32::post_text("a");
            win32::post_mouse_button(win32::Button::Left, true, 91, 34);
            win32::post_mouse_button(win32::Button::Left, false, 93, 35);
            win32::post_mouse_wheel(-120, 127, 48);
            win32::post_message(0x400, 0, kHourglass);          // ask the window thread to change the pointer
            if (probe.stop == Stop::EndFlag) win32::post_text("b");  // must stay in the queue
        }
        return kReadyTime;
    }
    void set_cursor(uint32_t cursor) override {
        if (cursor != kHourglass) return;
        received = true;
        auto& s = sim::program();
        g_record.add("pointer", cursor, sim::host().random_state());
        g_record.add("input", u(s.menu->input_first), u(s.menu->input_end));
        for (int32_t i = 0; i < s.menu->input_end; ++i) {
            const auto& m = s.menu->input[i];
            g_record.add("message", u(m.message), m.first);
            g_record.hash.add(m.second);
        }
        if (stop == Stop::EndFlag) s.window_ends = 1;
        else if (ref<uint8_t>(kRunWindow) == 0xe9) guest::request_exit(0); // native handle_message returns false on host shutdown
    }
    static uint32_t wait_for_quit() {
        // The original saw an empty queue. Deliver WM_QUIT as it goes to sleep, then let WaitMessage and GetMessage run.
        win32::post_message(0x12, 0, 0);
        return call(guest::find_export("user32", "WaitMessage"));
    }
    bool run(Stop how) {
        stop = how;
        auto& s = sim::program();
        s.window_is_ready = s.window_ends = 0;
        s.window = s.window_thread = 0;
        s.menu = nullptr;
        s.sound = nullptr;
        s.display = nullptr;
        s.portraits = nullptr;
        sim::gui::ports().receive_messages(nullptr);
        sim::gui::ports().has_focus() = 0;
        if (stop != Stop::AlreadyOpen) win32::close_window();   // otherwise opening a second window fails
        win32::set_pointer(0x7f00);
        win32::Host* const before = win32::g_host;
        win32::g_host = this;
        ref<addr>(kTime) = guest::stdcall_thunk<window_time>("timeGetTime");
        if (stop == Stop::Quit) ref<addr>(kWait) = guest::stdcall_thunk<wait_for_quit>("WaitMessage");
        call(kRunWindow, {0});
        win32::g_host = before;
        if (s.window_thread != sim::host().thread_id() || s.window_is_ready != 1) return false;
        if (stop == Stop::AlreadyOpen)
            return !s.window && s.window_ends == 1 && !s.menu && !s.sound && !s.display && !s.portraits && !sent;
        if (!sent || !received || !s.window || s.window_ends != (stop == Stop::EndFlag) || s.menu->input_end != 5 ||
            sim::host().random_state() != kReadyTime || !sim::gui::ports().has_focus()) return false;
        // Both closed the window: new input must not be accepted. The original also posts WM_QUIT on destruction.
        win32::post_text("c");
        win32::Message m;
        const auto character = [&] { return win32::take_message(m, 0, 0x102, 0x102); };
        if (stop == Stop::EndFlag && (!character() || m.first != 'b')) return false;
        return !character();
    }
};
} // namespace
TEST_F(LoopCompare, WindowThread) {
    on_guest([] {
        prepare();
        const Installed native(install);
        using enum WindowProbe::Stop;
        for (const auto stop : {AlreadyOpen, EndFlag, Quit}) {
            // Different heaps (DirectDraw, the authors' debug window, native surfaces): compare the observations and sound calls.
            const Comparison c = native.compare([=] { return uint32_t(WindowProbe{}.run(stop)); },
                                                {.ignore = {{0x400000, 0x7fffffff}, {0x80000000, 0x7fffffff}}});
            EXPECT_TRUE(c) << "stop " << int(stop) << ": " << c;
            EXPECT_EQ(c.original_result, 1u) << "stop " << int(stop);
        }
    });
}
TEST_F(LoopCompare, MainMenu) {
    using enum sim::MenuPage;
    struct Wish { sim::MenuPage page; const char* saved_game = ""; bool closes_upper = false; };
    static constexpr Wish kWishes[] = {{Main}, {Campaigns}, {Same}, {FreeGame}, {Character}, {LoadGame}, {Options}, {Main}, {Options, "", true}, {LoadGame}, {Play}, {Character}, {PlaySavedGame}, {FreeGame},
                                       {LoadGame}, {PlaySavedGame, "a file"}, {Nothing}, {Campaigns}, {sim::MenuPage(99)}, {Nothing}, {Play}, {Main}, {Main}, {LoadGame}};
    static addr stand_ins[5];
    on_guest([&] {
        prepare_loop([](uint32_t pass) {
            sim::ProgramState& s = sim::program();
            const auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
            g_record.add("pass", u(menu.count), u(int32_t(s.page)));
            for (int32_t i = 0; i < menu.count; ++i) if (menu.windows[i]) g_record.add("window", menu.windows[i]->handler, u(menu.windows[i]->count));
            g_record.add("upper page", bool(s.upper_page), u(int32_t(s.next_page)));
            if (pass == std::size(kWishes)) {                       // what is deleted has a test of its own; here is the order
                constexpr addr kOwned[] = {kMenu, 0x57c5ec, 0x57c5c8, 0x57ba10, 0x57c5cc};  // the menu, portraits, screen, names, sprites
                for (size_t i = 0; i < std::size(kOwned); ++i) ref<addr>(kOwned[i]) = stand_ins[i];
                ref<addr>(kSound) = 0;
                return end_program();
            }
            const Wish& w = kWishes[pass];
            if (w.closes_upper) call(0x4052a0);
            std::strcpy(s.settings.saved_game, w.saved_game);
            s.game_is_left = 5;
            s.next_page = w.page;
        });
        replace(0x404af0, [](Call&) { g_record.add("game", u(sim::program().game_is_left), 0, sim::program().settings.saved_game); }, 0);
        for (uint32_t i = 0; i < std::size(stand_ins); ++i) stand_ins[i] = stand_in(i);
        const Installed native(install);
        const auto run = [] {
            seed(11);
            queue_message();
            call(0x4052c0);
            const sim::ProgramState& s = sim::program();
            g_record.add("cities", u(s.campaign_cities.count));
            for (int32_t i = 0; i < s.campaign_cities.count; ++i) g_record.add("city", 0, 0, s.campaign_cities.at<char>(i));
            g_record.add("left", s.library.value, s.names.value == stand_ins[3]);
        };
        CompareOptions o;
        ignore_file_access(o);
        o.unset = kWindowMakers;
        o.unset->push_back({0x5317b0, 0x14, 7});                    // add sprite
        expect_same(native, "main menu", run, o);
        EXPECT_GT(lines, 100u);
    });
}
// From the settings to the game's end, with some passes of the loop. No thread of the game runs. The pages in between have tests of their own and
// use the heap in another order, so this one compares which steps are taken, in which order, and the state of the game in every pass.
// The whole program, which here has a window already: from the first line to the main menu, whose first pass ends it. Compared are the steps
// and what they have made; what is loaded has tests of its own.
TEST_F(LoopCompare, Program) {
    static addr stand_ins[7];
    on_guest([&] {
        prepare_loop([](uint32_t) {
            const sim::ProgramState& s = sim::program();
            g_record.add("pass", u(s.menu->count), u(s.is_busy));
            if (!s.names || s.page != sim::MenuPage::Main || s.next_page != sim::MenuPage::Same) return; // not in the main menu yet
            g_record.add("sprites", u(s.library->sprite_count()), s.library->detail());
            g_record.add("directory", 0, 0, ptr<char>(0x57c278));
            g_record.add("cities", u(s.campaign_cities.count), sim::host().random_state());
            for (const auto* const archives : {s.files.get(), s.map_files.get()}) g_record.add("archives", u(archives->count));
            const addr text = scratch_text;
            for (uint32_t look = 0; look < 20; ++look) { s.names->full_name(int32_t(look), ptr<char>(text), " "); g_record.add("name", look, 0, ptr<char>(text)); }
            constexpr addr kOwned[] = {kMenu, 0x57c5ec, 0x57c5c8, 0x57ba10, 0x57c5cc, 0x57c5d8, 0x57c5dc};  // the last two: both archives
            for (size_t i = 0; i < std::size(kOwned); ++i) ref<addr>(kOwned[i]) = stand_ins[i];
            ref<addr>(kSound) = 0;
            end_program();
        });
        scratch_text = guest::alloc(260);
        replace(0x54f167, [](Call& c) { g_record.add("thread", c.args[0]); ref<int32_t>(0x57c5d4) = 1; c.r.eax = 1; }, 0);     // of the window, which is ready
        watch<0x406910, 1, 0, 7>();                                 // the loading window
        const addr log = stand_in(0);                               // a window of the authors that is never opened; the native code has none
        ref<uint32_t>(log + 4) = 0;
        ref<addr>(log + 8) = guest::make_thunk("nothing", [](Call&) {}, 4);
        ref<addr>(0x57c1e0) = log;
        ref<uint32_t>(0x57c5d4) = 0;
        for (uint32_t i = 0; i < std::size(stand_ins); ++i) stand_ins[i] = stand_in(i);
        const addr command = guest::strdup("\"one word\" two");
        const Installed native(install);
        CompareOptions o;
        o.ignore = {{0x400000, 0x7fffffff}, {0x80000000, 0x7fffffff}};
        o.timeout_ms = 200'000;
        expect_same(native, "program", [command] {
            queue_message();
            sim::program().next_page = sim::MenuPage::Main;         // as when the program starts
            g_record.add("result", thiscall(0x403d90, 0, {0x400000, 0, command, 1}));
            const sim::ProgramState& s = sim::program();
            g_record.add("left", u(s.window_ends), u(s.is_busy));
            g_record.add("options", u(s.options.version), u(s.options.autosave_minutes));
        }, o);
        EXPECT_GT(lines, 30u);
    });
}
static void end_threads(sim::Game& g) {                             // those that were never started
    g.timers().stopped = 1;
    ref<int32_t>(g.clock_object().value + 0x24) = 1;
    ref<int32_t>(ref<addr>(to_guest(&g) + 0x90) + 0x04) = 1;        // of the computer players
}
TEST_F(LoopCompare, Game) {
    static bool ends_program, is_damaged;
    std::filesystem::create_directories(dir / "Save/Games");
    const char* const saves = std::getenv("PC2_SAVE_DIR");
    const std::filesystem::path save = (saves ? std::filesystem::path(saves) : std::filesystem::path(std::getenv("PC2_GAME_DIR") ? std::getenv("PC2_GAME_DIR") : ".").parent_path() / "saves-reference") / "third-quarter.piz";
    if (!std::filesystem::exists(save)) GTEST_SKIP() << save << " is missing";
    std::filesystem::copy_file(save, dir / "Save/Games/save_998.piz", std::filesystem::copy_options::overwrite_existing);
    on_guest([&] {
        prepare();
        static addr change_scene, last_game;                        // both loops call it first in every pass
        change_scene = guest::hook(0x485bb0, "change scene", [](Call& c) {
            constexpr uint32_t kPasses = 6;
            static uint32_t passes;
            thiscall(change_scene, c.r.ecx);
            const auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
            g_record.add("pass", u(menu.count), ref<uint32_t>(0x56b40c));
            sim::Game& g = ref<sim::Game>(last_game = c.r.ecx);
            g_record.add("game", u(g.view()), u(g.clock().running));
            g_record.add("timers", g.steps_timer() != -1, g.drawing_timer() != -1);
            g_record.add("acts", u(g.windows_act()), g.goes_on());
            g_record.add("clock", g.clock().total_hours, g.clock().year);
            g_record.add("people", u(g.people().count), u(g.company_count()));
            for (int32_t i = 0; i < sim::kCompanies; ++i) if (auto* const company = g.company(i).get()) g_record.add("money", u(i), u(int32_t(company->money())));
            if (++passes < kPasses) return;
            end_threads(g);
            if (ends_program) end_program();
            else g.goes_on() = 0;
        }, 0, 5);
        silence<0x54f167, 0, false>();
        watch<0x406910, 1, 0, 7>();                                 // the loading window
        // The user reads the message box and closes it.
        static addr draw;
        draw = guest::hook(0x526100, "draw", [](Call& c) {
            auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
            if (menu.box_is_open && !menu.box_is_answered) {
                const auto& w = *menu.modal;
                g_record.add("message", u(w.count), u(w.area.right - w.area.left));
                menu.box_is_answered = 1;
            }
            c.r.eax = thiscall(draw, c.r.ecx, {c.args[0]});
        }, 0, 7);
        // A damaged file has a version that nobody knows.
        static addr read;
        read = guest::hook(0x54cbc1, "read", [](Call& c) {
            constexpr uint32_t kVersionBytes = 4;
            c.r.eax = thiscall(read, c.r.ecx, {c.args[0], c.args[1]});
            if (!is_damaged || c.args[1] != kVersionBytes || !ref<addr>(kGame)) return;
            is_damaged = false;                                     // told already
            sim::Game& g = ref<sim::Game>(ref<addr>(kGame));
            g_record.add("version", ref<uint32_t>(c.args[0]));
            ref<uint32_t>(c.args[0]) = 0;
            g.load_destroyed_it() = ends_program;                   // then there is no pass at all
            end_threads(g);
        }, 8, 5);
        const Installed native(install);
        struct Way { const char* name; const char* saved_game; int32_t mission; bool ends_program, is_damaged; };
        for (const Way& w : {Way{"new game", "", 0, false, false}, {"campaign, then the end", "", 3, true, false}, {"saved game", "Save\\Games\\save_998.piz", 0, false, false},
                             {"damaged game", "Save\\Games\\save_998.piz", 0, false, true}, {"damaged game that ends the program", "Save\\Games\\save_998.piz", 0, true, true}}) {
            ends_program = w.ends_program;
            is_damaged = w.is_damaged;
            const auto run = [&w] {
                seed(4711);
                call(0x4050e0);
                auto& s = ref<sim::GameSettings>(kSettings);
                s.free_game = !w.mission; s.mission = w.mission; s.population = 250; s.difficulty = 5; s.play_time = 11; s.most_headquarters = 6;
                std::strcpy(s.city, "ber");
                std::strcpy(s.saved_game, w.saved_game);
                ref<int32_t>(0x57c24c) = 2003;                      // the last year of the mission before
                ref<int32_t>(0x57c254) = 1'000;
                if (ref<uint8_t>(0x4058d0) == 0xe9) sim::run_game();    // called directly: the program has a hook of its own there, which refuses files that are missing
                else call(0x404af0);
                g_record.add("left", ref<addr>(kGame), ref<uint32_t>(0x56b40c));
                if (last_game) g_record.add("timers", ref<sim::Game>(last_game).steps_timer() != -1, ref<sim::Game>(last_game).drawing_timer() != -1); // still there in freed memory
                g_record.add("windows", u(ref<sim::gui::MenuSystem>(ref<addr>(kMenu)).count));
                g_record.add("saved game", 0, 0, s.saved_game);
            };
            CompareOptions o;
            o.ignore = {{0x400000, 0x7fffffff}, {0x80000000, 0x7fffffff}};
            o.timeout_ms = 100'000;
            expect_same(native, w.name, run, o);
        }
        EXPECT_GT(lines, 100u);
    });
}
// A whole game: the object, the city, companies and players. Then the end of the program is signalled, so that run_game() goes from
// the first step to the last one without a single picture.
class NewGameCompare : public StartCompare {
protected:
    void run(const std::string& what, const std::function<void(sim::GameSettings&)>& choose, bool to_the_end = false) {
        on_guest([&] {
            prepare();
            silence<0x54f167, 1, false>();                          // threads
            const Installed native(install);
            const auto start = [&choose, to_the_end] {
                seed(4711);
                call(0x4050e0);
                auto& s = ref<sim::GameSettings>(kSettings);
                std::strcpy(s.companies[0].player_name, "Ann Other");
                std::strcpy(s.companies[0].company_name, "Pizza Other");
                std::strcpy(s.city, "ber");
                s.companies[0].money = 100;
                choose(s);
                call(0x406910, {0});
                const addr g = call(0x54e221, {sim::kGameBytes});
                std::memset(ptr(g), 0x55, sim::kGameBytes);
                thiscall(0x4811b0, g, {0});
                thiscall(0x481d90, g);
                if (!to_the_end) return;
                ref<sim::Game>(g).timers().stopped = 1;             // the threads that were never started have ended
                ref<int32_t>(ref<addr>(g + 0x94) + 0x24) = 1;
                ref<int32_t>(ref<addr>(g + 0x90) + 0x04) = 1;
                thiscall(0x4817a0, g, {1});
                ref<addr>(kGame) = 0;
                g_record.add("saved game", ref<uint8_t>(0x57bb54));
            };
            CompareOptions o = Files::other_file_access(false);
            o.ignore.emplace_back(0x56d160, uint32_t(installer::kProgramFurnitureBytes)); // the original writes English names into the program's own table
            o.ignore.emplace_back(call(0x553606, {}), 4);           // the C library's errno: the original looks for files with it
            o.timeout_ms = 60'000;
            o.unset = kWindowMakers;
            expect_same(native, what, start, o);
        });
    }
};
TEST_F(NewGameCompare, Free) { run("free game", [](sim::GameSettings& s) { s.free_game = 1; s.population = 250; s.difficulty = 5; s.play_time = 11; s.most_headquarters = 6; }); }
TEST_F(NewGameCompare, ToTheEnd) { run("game from beginning to end", [](sim::GameSettings& s) { s.free_game = 1; s.population = 250; s.difficulty = 5; s.play_time = 11; s.most_headquarters = 6; }, true); }
TEST_F(NewGameCompare, FreeWithGapsAndTalents) {
    run("free game", [](sim::GameSettings& s) {
        s.free_game = 1; s.population = 400; s.difficulty = 11; s.play_time = 5; s.most_headquarters = 3;
        s.companies[1].takes_part = 0;
        for (const int i : {2, 4, 5}) { s.companies[i].takes_part = 1; s.companies[i].money = 40 + 30 * i; s.companies[i].more_talent = 7 - 3 * i; }
        s.companies[0].colour = s.companies[2].colour;
        s.companies[0].logo = s.companies[4].logo;
        s.companies[0].money = 150;
    });
}
TEST_F(NewGameCompare, Mission) { run("mission", [](sim::GameSettings& s) { s.mission = 1; s.difficulty = 3; }); }
TEST_F(NewGameCompare, LastMission) { run("last mission", [](sim::GameSettings& s) { s.mission = 9; s.difficulty = 7; std::strcpy(s.city, "mos"); ref<int32_t>(0x57c254) = 100; }); }

// ---- in a running game -------------------------------------------------------------------------------------------------------
class RunningCompare : public StartCompare {
protected:
    void SetUp() override {
        StartCompare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        load("third-quarter.piz");
    }
};
TEST_F(RunningCompare, Ingredients) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        const Installed native(install);
        const auto move = [] {
            sim::Game& g = running();
            auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
            g.view() = 5;
            for (const bool has_sprite : {false, true}) {
                if (has_sprite) {
                    std::strcpy(ptr<char>(buffer + 0x100), "zutaten\\ZA01A_00.spr");
                    g_record.add("cursor", thiscall(0x527950, to_guest(&menu), {buffer + 0x100}) != 0);
                }
                for (int y = 20; y < 600; y += 70) for (int x = 20; x < 800; x += 45) {
                    ref<uint8_t>(0x57c5e5) = (x + y) % 9 == 0;
                    if (has_sprite) { menu.cursor->x = x; menu.cursor->y = y; }
                    event(0, 0, 18, to_guest(&point(x, y)));
                    g_record.add("shown", ref<uint8_t>(0x57c5e4), ref<uint8_t>(0x57c5e6));
                    g.page_number(5) = x % 3 ? 2 : x % 2 ? 7 : 1;
                    if (x % 4 == 0) event(0, 0, 21, 0);
                    ref<uint8_t>(0x563870) = x % 5 != 0;
                    if (has_sprite) g_record.add("turned", thiscall(0x527aa0, to_guest(&menu)), thiscall(0x527ab0, to_guest(&menu)));
                }
            }
        };
        CompareOptions o;
        o.unset.emplace();
        expect_same(native, "ingredient", move, o);
        EXPECT_GT(lines, 200u);
    });
}
TEST_F(RunningCompare, SoundsOfElements) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        const Installed native(install);
        const auto press = [] {
            sim::Game& g = running();
            const addr menu = ref<addr>(kMenu), number = thiscall(0x523ad0, menu, {10, 10, 300, 300, 0}), w = thiscall(0x528040, menu, {number, 0});
            constexpr const char* kFiles[] = {"PB06_00.spr", "PB07_00.spr", "PB07x__00.spr", "PB07y__00.spr", "PB07X__00.spr", "PB07Y__00.spr", "PB09_00.spr", "PB11_00.spr", "PB13_00.spr",
                                              "PB20_00.spr", "PB22_00.spr", "PB24_00.spr", "PB25_00.spr", "PB26_00.spr", "PB27_00.spr", "TABPB01__00.spr", "tabpb02__00.spr", "ZUTABPB__00.spr"};
            uint32_t id = 1;
            for (const char* const f : kFiles) {
                std::strcpy(ptr<char>(buffer), f);
                g_record.add("button", thiscall(0x52f5b0, w, {id++, 5, 5, buffer, 0, 0}), 0, f);
            }
            for (const uint32_t more : {0x42eu, 0x42fu, 0x430u, 0x431u, 0x43bu, 6999u, 7000u, 7010u, 7011u}) {
                std::strcpy(ptr<char>(buffer), "PB13_00.spr");
                thiscall(0x52f5b0, w, {more, 5, 5, buffer, 0, 0});
            }
            const addr main = g.main_window().value, slot = ref<addr>(kGame);
            for (const int where : {0, 1, 2, 3}) {                  // in the main menu; in the game; in its main window; in its tabs
                ref<addr>(kGame) = where ? slot : 0;
                g.main_window().value = where == 2 ? w : main;
                if (where == 3) g.tabs().value = w;
                for (const int view : {1, 5}) for (uint32_t kind = 0; kind < 4; ++kind) for (uint32_t moment = 0; moment < 4; ++moment) {
                    g.view() = view;
                    for (uint32_t i = 1; i < id; ++i) call(0x405640, {w, i, kind, moment});
                    for (const uint32_t more : {0x42eu, 0x42fu, 0x430u, 0x431u, 0x43bu, 6999u, 7000u, 7010u, 7011u}) call(0x405640, {w, more, kind, moment});
                    g_record.add("round", kind, moment);
                }
            }
        };
        CompareOptions o;
        o.unset.emplace();
        expect_same(native, "buttons", press, o);
        EXPECT_GT(lines, 300u);
    });
}
