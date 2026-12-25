// The start of the program, its settings, how a game is made, and what the game does when the window system tells it something.
#include "drawing_objects.h"
#include "installed.h"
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
#include "sim/gui_window.h"
#include "sim/names.h"
#include "sim/program.h"
#include "sim/restaurant.h"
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
    static inline uint32_t can_place;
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
    // Only what native code calls by its address, too. The missions (0x502ce0, 0x502f10) are called directly by the hour of a player, so both
    // sides run them; their letters go through 0x54aa10.
    static void silence_game() {
        silence<0x48d420, 2>(); silence<0x48d4c0, 2>(); silence<0x48bb70, 1>(); silence<0x48bda0, 0>();
        silence<0x48c160, 1>(); silence<0x48a4c0, 1>(); silence<0x48bae0, 0>(); silence<0x482b30, 0>(); silence<0x4a21a0, 0, false>();
        silence<0x54aa10, 8, false>(); silence<0x489bc0, 2>();
        silence<0x4a9320, 2, false>(); silence<0x48b8a0, 3>(); silence<0x48b570, 0>();
        replace(0x489180, [](Call& c) { note<0x489180, 6>(c); c.r.eax = can_place; }, 24);
    }
    // Only the functions of this part. They call native functions of others directly, which then need their surroundings.
    static void install() {
        port::connect_recipes();
        port::set_employee_ports();
        port::set_building_ports();
        port::set_city_ports();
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
        for (uint32_t s = 1; s <= 5; ++s) expect_same(native, "for the first time", [s] { win32::g_options.registry_file = "/nonexistent/none"; seed(s); call(0x406a90); });
        for (uint32_t s = 1; s <= 5; ++s)
            expect_same(native, "written and read", [s] {
                seed(s);
                for (uint32_t i = 0; i < 0x164; ++i) ref<uint8_t>(0x57b8a8 + i) = uint8_t(i * s);
                for (uint32_t i = 0; i < 16; ++i) ref<uint8_t>(0x575090 + i) = uint8_t(i ^ s);
                call(0x406cd0);
                std::memset(ptr(0x57b8a8), 0x77, 0x164);
                std::memset(ptr(0x575090), 0x77, 16);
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
    template <addr F> static void open_plain_page(Call& c) {
        g_record.add("open", F);
        const addr menu = ref<addr>(kMenu);
        ref<uint32_t>(c.args[0]) = thiscall(0x523ad0, menu, {10, 10, 300, 300, 0});
        c.r.eax = thiscall(0x528040, menu, {ref<uint32_t>(c.args[0]), 0});
    }
};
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
            g_record.add("upper page", s.upper_page.value, u(int32_t(s.next_page)));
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
        replace(0x476920, open_plain_page<0x476920>, 0); replace(0x474df0, open_plain_page<0x474df0>, 0); replace(0x472da0, open_plain_page<0x472da0>, 0);
        replace(0x4750b0, open_plain_page<0x4750b0>, 0); replace(0x46e960, open_plain_page<0x46e960>, 0); replace(0x46dbd0, open_plain_page<0x46dbd0>, 0);
        silence<0x4cdac0, 1, false>(); silence<0x4cbcd0, 1, false>(); silence<0x4cded0, 1, false>(); silence<0x4c7d80, 1, false>(); silence<0x4c7110, 1, false>();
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
        o.unset = kWindowMakers;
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
    static bool is_in_menu;
    on_guest([&] {
        prepare_loop([](uint32_t) {
            const sim::ProgramState& s = sim::program();
            g_record.add("pass", u(s.menu->count), u(s.is_busy));
            if (!is_in_menu) return;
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
        replace(0x4ce9d0, [](Call& c) { g_record.add("film", c.args[0], 0, ptr<char>(c.args[1])); }, 0);
        replace(0x476920, [](Call& c) { is_in_menu = true; open_plain_page<0x476920>(c); }, 0);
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
        static addr change_scene;                                   // both loops call it first in every pass
        change_scene = guest::hook(0x485bb0, "change scene", [](Call& c) {
            constexpr uint32_t kPasses = 6;
            static uint32_t passes;
            thiscall(change_scene, c.r.ecx);
            const auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
            g_record.add("pass", u(menu.count), ref<uint32_t>(0x56b40c));
            sim::Game& g = ref<sim::Game>(c.r.ecx);
            g_record.add("game", u(g.view()), u(g.clock().running));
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
        watch<0x4dd650, 1, 4, 8>();                                 // the year of a campaign
        watch<0x48d0c0, 0, 0, 9>();                                 // the timers stop
        watch<0x483c40, 1, 4, 7>();                                 // the page is closed
        replace(0x526870, [](Call& c) { g_record.add("message", 0, 0, ptr<char>(c.args[2])); }, 0);
        static const addr part = guest::strdup("a part");
        static addr load;
        load = guest::hook(0x488110, "load", [](Call& c) {
            g_record.add("load", is_damaged);
            if (!is_damaged) { c.r.eax = thiscall(load, c.r.ecx, {c.args[0], c.args[1]}); return; }
            sim::Game& g = ref<sim::Game>(c.r.ecx);
            g.load_destroyed_it() = ends_program;                   // then there is no pass at all
            end_threads(g);
            ref<addr>(c.args[1]) = part;
            c.r.eax = 0;
        }, 8, 6);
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
TEST_F(RunningCompare, Keys) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence_game();
        const Installed native(install);
        constexpr int kKeys[] = {1, 2, 3, 4, 6, 0xb, 0xd, 0xf, 0x11, 0x13, 0x14, 0xc, 0x20, 'a', 'g', 'm', 0x130, 0x131, 0x132, 0x133, 0x134, 0x139, 0x13a, 0x13b, 0x13c, 0x13d, 0x13e,
                                 0x140, 0x141, 0x142, 0x190, 0x191, 0x192};
        for (int view = 1; view <= 9; ++view) for (const int cheats : {0, 1})
            expect_same(native, "view " + std::to_string(view), [&, view, cheats] {
                sim::Game& g = running();
                for (const int paused : {0, 1}) for (const int page : {1, 3}) for (const int k : kKeys) {
                    g.view() = view;
                    g.paused() = paused;
                    g.page_number(4) = page;
                    ref<int32_t>(0x57c5b4) = cheats;
                    ref<int32_t>(0x57c608) = 3;                     // no key of these is the next one of the secret word but Ctrl+L
                    if (k % 3 == 0) g.shown_restaurant() = nullptr;
                    event(0, 0, 14, u(k));
                    g_record.add("key", u(k), g.shown_building().value);
                    g_record.add("clock", u(g.clock().step_ms), u(ref<int32_t>(0x57c608)));
                }
            });
        // By itself: the native sounds and the original ones do not understand each other's output.
        for (const int cheats : {0, 1})
            expect_same(native, "sound", [cheats] {
                ref<int32_t>(0x57c5b4) = cheats;
                for (int i = 0; i < 3; ++i) event(0, 0, 14, 0x13f);
            });
        expect_same(native, "secret word", [] { for (const uint32_t k : {0x13u, 0x14u, 'x' + 0u, 0xfu, 0xcu, 0x10u, 0xbu}) { event(0, 0, 14, k); g_record.add("cheats", u(ref<int32_t>(0x57c5b4)), u(ref<int32_t>(0x57c608))); } });
        expect_same(native, "no secret word", [] { for (const uint32_t k : {0x14u, 0x13u, 0x13u, 0x14u, 0xcu, 0xfu}) event(0, 0, 14, k); });
        static uint32_t answer;
        const addr handler = guest::make_thunk("dialog", [](Call& c) { note<1, 3>(c); if (c.args[3] && c.args[1] % 2 == answer) ref<uint32_t>(c.args[3]) = 1; }, 0);
        for (const uint32_t a : {0u, 1u})
            expect_same(native, "dialog", [&, a] {
                answer = a;
                sim::Game& g = running();
                auto* const w = g.main_window().get();
                w->handler = handler;
                g.dialog() = w;
                for (const int k : kKeys) event(0, 0, 14, u(k));
                g.dialog() = nullptr;
                // Not without a dialog but with a window: the original then looks at a variable that it has never set.
                ref<addr>(0x57df90) = to_guest(w);                  // a film
                for (const int k : kKeys) event(0, 0, 14, u(k));
            });
        EXPECT_GT(lines, 5'000u);
    });
}
TEST_F(RunningCompare, News) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence_game();
        const Installed native(install);
        constexpr int32_t kNews[] = {-0x18684, -0x18683, -0x1862c, -0x18623, -0x18622, -0x1861a, -0x18619, -0x18618, -0x1860a, -0x18609, -0x18608, -0x18607, -0x18606, -0x18685, 23, 32, 31, 13};
        for (int view = 1; view <= 7; ++view)
            for (const bool in_menu : {false, true})
                expect_same(native, "view " + std::to_string(view), [&, view, in_menu] {
                    sim::Game& g = running();
                    g.windows_act() = g.rivals_act() = g.figures_act() = 0;     // the hour waits for the others
                    const addr slot = ref<addr>(kGame);
                    seed(u(view));
                    for (int round = 0; round < 6; ++round) for (const int32_t n : kNews) {
                        if (n == -0x18622 && view != 1 && !in_menu) continue;   // draws the pages that are really open
                        ref<addr>(kGame) = slot;
                        g.view() = view;
                        ref<int32_t>(0x56b40c) = round % 2;
                        g.player(0)->tasks()->hours_left() = round % 2;
                        g.missions().hours_to_offer() = 100;                    // offers are silenced only in the original
                        g.found_building() = round % 3 ? g.played_city().buildings().at<sim::Building>(round * 5) : nullptr;
                        std::strcpy(ptr<char>(buffer), "somebody");
                        if (in_menu && n != -0x18609) ref<addr>(kGame) = 0;
                        event(0, 0, u(n), buffer);
                        ref<addr>(kGame) = slot;
                        g_record.add("news", u(n), g.shown_building().value);
                    }
                });
        EXPECT_GT(lines, 500u);
    });
}
TEST_F(RunningCompare, StepOfTheGame) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence<0x488c00, 0>();
        const Installed native(install);
        expect_same(native, "step", [] {
            g_record.add("answer", call(0x481190));
            ref<addr>(kGame) = 0;
            g_record.add("in the main menu", call(0x481190));
        });
        EXPECT_EQ(lines, 3u);
    });
}
TEST_F(RunningCompare, Furniture) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence_game();
        const Installed native(install);
        const auto place = [](int state) {
            sim::Game& g = running();
            sim::Restaurant& r = *g.company(g.own_company())->restaurants().at<sim::Restaurant>(0);
            g.view() = 4;
            g.shown_restaurant() = &r;
            g.shown_map() = r.map();
            sim::Map& map = *r.map();
            std::vector<int32_t> free_cells;                        // no wall and nothing on it
            for (int32_t i = 0; i < map.cell_count(); ++i) if (const auto* const s = map.cell(i)->state.get(); s && s->walkable && s->object.sprite < 0 && !s->figures) free_cells.push_back(i);
            g_record.add("free", u(int32_t(free_cells.size())));
            for (int n = 0; n < 12; ++n) {
                sim::Furniture& like = *r.furniture().at<sim::Furniture>(n * 3 % r.furniture().live);
                const int32_t cell = free_cells[size_t(n) * 5 % free_cells.size()];
                can_place = n % 4 != 3;
                g.page_number(4) = n % 5 ? 3 : 1;
                g.page_state() = state;
                g.ignores_click() = n == 6;
                const auto& under_mouse = *map.cell(free_cells[size_t(n) * 11 % free_cells.size()]);
                const int x = under_mouse.x - map.view_x(), y = under_mouse.y - map.view_y();
                g_record.add("move");
                event(0, 0, 18, to_guest(&point(x, y)));
                g_record.add("cell", u(g.placed_column()), u(g.placed_row()));
                g.placed_column() = cell % map.columns();
                g.placed_row() = cell / map.columns();
                g.placed_type() = like.type();
                g.placed_variant() = like.variant();
                map.ghost_sprite() = like.sprite();
                map.field_60() = 1;
                event(0, 0, 15, to_guest(&point(x, y)));
                g_record.add("placed", g.shown_furniture().value, u(g.placed_type()));
                g_record.add("money", u(int32_t(g.company(g.own_company())->money())));
            }
        };
        for (const int state : {0, 11}) {
            CompareOptions o;
            o.unset.emplace();
            expect_same(native, "state " + std::to_string(state), [&] { place(state); }, o);
        }
        EXPECT_GT(lines, 100u);
    });
}
TEST_F(RunningCompare, Ingredients) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence_game();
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
TEST_F(RunningCompare, SmallMap) {
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        prepare();
        silence_game();
        const Installed native(install);
        for (int view = 1; view <= 7; ++view)
            expect_same(native, "view " + std::to_string(view), [view] {
                sim::Game& g = running();
                auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(kMenu));
                const auto* const w = menu.find(g.small_map_number());
                const auto feel = [&] { uint32_t n = 0; for (int32_t i = 0; i < w->count; ++i) { int32_t id; n += u(w->at(i, id)->feels_mouse); } g_record.add("feel", n, u(w->count)); };
                const auto tell = [&](uint32_t id, uint32_t note, uint32_t value) {
                    call(0x481840, {to_guest(w), id, note, value});
                    g_record.add("shown", g.shown_building().value, g.shown_restaurant().value);
                    g_record.add("state", u(int32_t(g.drag())), u(g.person_was_chosen()));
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
                    tell(99'999, note, to_guest(&point(x, y)));
                    g_record.add("point", u(ref<sim::Point>(buffer).x), u(ref<sim::Point>(buffer).y));
                    feel();
                }
                for (const uint32_t on : {0u, 1u, 0u}) { thiscall(0x481d30, to_guest(&g), {on}); feel(); }
            });
        EXPECT_GT(lines, 1'000u);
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
