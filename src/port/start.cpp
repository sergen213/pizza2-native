// The start of the program, its main menu, the life of a game and the events that the window system has for it.
#include "port/start.h"
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <initializer_list>
#include <map>
#include <string>
#include "game/internal.h"
#include "port/company.h"
#include "port/films.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/screen.h"
#include "port/screen_parts.h"
#include "port/texts.h"
#include "sim/film_screen.h"
#include "sim/archives.h"
#include "sim/building.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/furniture.h"
#include "sim/game_start.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_picture.h"
#include "sim/messages.h"
#include "sim/names.h"
#include "sim/picture.h"
#include "sim/player.h"
#include "sim/portraits.h"
#include "sim/program.h"
#include "sim/restaurant.h"
#include "sim/rivals.h"
#include "sim/sound.h"
#include "sim/sprite_library.h"
#include "sim/surface.h"
#include "win32/host.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
using sim::gui::Kind;
using sim::gui::MenuSystem;
using sim::gui::Note;
using sim::gui::Window;
namespace {
constexpr addr kRunWindow = 0x4047b0, kElementSound = 0x405640, kGameEvent = 0x4058d0, kRunGame = 0x404af0, kShowLoading = 0x406910, kReadOptions = 0x406a90, kStepGame = 0x481190,
               kDrawGame = 0x485120, kDrawMap = 0x485140, kSmallMapEvent = 0x481840, kGameVtable = 0x55c44c;
constexpr addr kEnd = 0x57c0d8, kWakesLoop = 0x57c5ac, kGame = 0x57c670;

addr at(const void* p) { return to_guest(p); }
uint32_t u(int32_t v) { return uint32_t(v); }
uint32_t system(addr import, std::initializer_list<uint32_t> arguments = {}) { return call(ref<addr>(import), arguments); }
template <class T, class... A> T* construct(addr constructor, uint32_t bytes, A... arguments) {
    return ptr<T>(thiscall(constructor, at(sim::host().allocate(bytes)), {uint32_t(arguments)...}));
}
void destroy_object(sim::Object* o) { if (o) thiscall(ref<addr>(o->vtable()), at(o), {1}); }
addr readable(const char* text) { return reinterpret_cast<uintptr_t>(text) < kArenaEnd ? at(text) : at(std::strcpy(&scratch<char>(), text)); }

// ---- the program -----------------------------------------------------------------------------------------------------------
struct Program final : sim::ProgramPorts {
    sim::ProgramState& state() override {
        static sim::ProgramState s{
            .window_thread = ref<uint32_t>(0x57ba14), .window = ref<uint32_t>(0x57c5d0), .window_is_ready = ref<int32_t>(0x57c5d4), .window_ends = ref<int32_t>(0x57c480),
            .menu = ref<sim::Ptr<MenuSystem>>(0x57c5e0), .display = ref<sim::Ptr<sim::Surface>>(0x57c5c8), .files = ref<sim::Ptr<sim::Archives>>(0x57c5d8),
            .map_files = ref<sim::Ptr<sim::Archives>>(0x57c5dc), .library = ref<sim::Ptr<sim::SpriteLibrary>>(0x57c5cc), .names = ref<sim::Ptr<sim::NameTable>>(0x57ba10),
            .portraits = ref<sim::Ptr<sim::Portraits>>(0x57c5ec), .sound = ref<sim::Ptr<sim::Sound>>(0x57ba0c), .campaign_cities = ref<sim::List>(0x57c590),
            .page = ref<sim::MenuPage>(0x57c5b8), .next_page = ref<sim::MenuPage>(0x56386c), .upper_page = ref<sim::Ptr<Window>>(0x57c5f0),
            .loading_window = ref<sim::Ptr<Window>>(0x57c5f4), .notice_is_read = ref<int32_t>(0x57de70), .is_busy = ref<int32_t>(0x56b40c), .game_is_left = ref<int32_t>(0x57c5c0),
            .options = ref<sim::UserOptions>(0x57b8a8), .sound_options = ref<sim::SoundOptions>(0x575090), .settings = ref<sim::GameSettings>(0x57bb20),
            .logos = ref<int32_t[8]>(0x57b768), .colours = ref<int32_t[8]>(0x57c258)};
        return s;
    }
    static constexpr addr kDirectory = 0x57c278;
    const char* directory() override { return ptr<char>(kDirectory); }
    void begin() override {
        constexpr addr kCreateEvent = 0x55c09c;
        ref<uint32_t>(kEnd) = system(kCreateEvent, {0, 1, 0, 0});
        ref<uint32_t>(kWakesLoop) = system(kCreateEvent, {0, 0, 0, 0});
        std::sprintf(ptr<char>(kDirectory), "%s\\", win32::kGuestDir);
    }
    void end() override { system(0x55c0a8, {ref<uint32_t>(kEnd)}); }            // CloseHandle
    void create_folders() override {
        for (const char* const name : {"Save", "Save\\Games", "Save\\Menu", "Save\\Piz"}) {
            std::error_code ignored;
            std::filesystem::create_directory(win32::host_path(name, true), ignored);
        }
    }
    void load_texts() override { port::load_texts(); }
    const char* language() override { return sim::texts()[0]; }
    const char* keep(const char* text) override {
        static std::map<std::string, addr> kept;
        addr& a = kept[text];
        if (!a) a = guest::strdup(text);
        return ptr<char>(a);
    }

    uint32_t read_setting(const char* name, void* to, uint32_t bytes) override { return win32::read_setting(name, to, bytes); }
    void write_setting(const char* name, const void* from, uint32_t bytes) override { win32::write_setting(name, from, bytes); }

    void start_window_thread() override { call(0x54f167, {kRunWindow, 0, 0}); }
    uint32_t open_window() override {
        const uint32_t window = win32::open_window(handle_window_message);
        sim::gui::ports().has_focus() = 1;
        return window;
    }
    bool handle_message() override { return win32::handle_message(100); }
    void close_window() override { win32::close_window(); }
    void wait_for_window() override { system(0x55c08c, {5}); }

    bool program_ends() override { return sim::gui::ports().is_ending(); }
    bool wait_in_main_menu() override { return game::wait_in_main_menu(); }
    bool plays_opening() override { return game::plays_opening(); }

    sim::Portraits* create_portraits(sim::Surface& s, sim::Archives& a) override {
        auto& p = *static_cast<sim::Portraits*>(sim::host().allocate(0xec));
        port::create_portraits(p, s, a);
        return &p;
    }
    int32_t portrait_count(int32_t part) override { return ref<int32_t>(0x58557c + u(part) * 4); }
    sim::NameTable* load_names(sim::Archives& a, const char* file) override { return construct<sim::NameTable>(0x402cf0, 0x18, at(&a), at(keep(file)), 0); }
    void destroy(sim::Object* o) override { destroy_object(o); }
    uint32_t game_event() override { return kGameEvent; }
    uint32_t element_sound() override { return kElementSound; }

    // By number: src/game watches the first and the last, src/game/widescreen.cpp the second.
    void read_options() override { call(kReadOptions); }
    void show_loading(bool grey) override { call(kShowLoading, {grey}); }
    void run_game() override { call(kRunGame); }
} g_program;

// ---- a game ---------------------------------------------------------------------------------------------------------------------
struct Start final : sim::GameStartPorts {
    sim::Ptr<sim::Game>& game_slot() override { return ref<sim::Ptr<sim::Game>>(kGame); }

    uint32_t game_vtable() override { return kGameVtable; }
    void destroy(sim::Object* o) override { destroy_object(o); }
    sim::Object* create_clock() override {
        auto* const clock = static_cast<sim::Object*>(sim::host().allocate(0x28));
        port::create_clock(at(clock), 0);
        return clock;
    }
    uint32_t drawing_function() override { return kDrawGame; }
    uint32_t step_function() override { return kStepGame; }
    uint32_t small_map_handler() override { return kSmallMapEvent; }

    void set_year(sim::Object& clock, int32_t year) override { port::set_year(at(&clock), u(year)); }
    int32_t campaign_year() override { return ref<int32_t>(0x57c24c); }
    int32_t& campaign_money() override { return ref<int32_t>(0x57c254); }

    // The original's file stream: its virtual base is behind an offset
    static addr base_of(uint32_t stream) { return stream + ref<uint32_t>(ref<addr>(stream) + 4); }
    uint32_t open_saved_game(const char* file) override {
        constexpr uint32_t kStreamBytes = 0x5c, kHeaderBytes = 0xf0, kReadBinary = 0xa1;
        const addr stream = at(construct<char>(0x54cc99, kStreamBytes, at(file), kReadBinary, ref<uint32_t>(0x55cc38), 1));
        if (ref<int32_t>(ref<addr>(base_of(stream) + 4) + 0x4c) == -1) {
            close_saved_game(stream);
            return 0;
        }
        thiscall(0x54cbc1, stream, {at(&scratch<char>()), kHeaderBytes});
        return stream;
    }
    const char* load(sim::Game& g, uint32_t file) override {
        sim::Ptr<const char> part;
        return load_game(g, file, part) ? nullptr : part.get();
    }
    void close_saved_game(uint32_t file) override { destroy_object(ptr<sim::Object>(base_of(file))); }

    void show_loading() override { g_program.show_loading(true); }
    bool wait_in_game() override { return game::wait_in_game(); }
    sim::Point& drag_distance() override { return ref<sim::Point>(0x57c660); }
    bool is_key_down(int32_t key) override { return system(0x55c258, {u(key)}) & 0x8000; }
    void wake_up() override { system(0x55c094, {ref<uint32_t>(kWakesLoop)}); }
    void change_scene(sim::Game& g) override { thiscall(0x485bb0, at(&g)); }     // src/game/widescreen.cpp has a hook here
    int32_t& step_phase() override { return ref<int32_t>(0x57c68c); }
    bool ask_about_key(Window& w, int32_t key) override {
        constexpr uint32_t kDoYouTakeKey = 0xfffe79a9;
        const StackMemory answer(4);
        ref<uint32_t>(answer.at()) = 0;
        call(w.handler, {at(&w), u(key), kDoYouTakeKey, answer.at()});
        return ref<uint32_t>(answer.at()) != 0;
    }
    bool end_film(Window* behind, int32_t key) override {
        const auto* const film = ptr<Window>(ref<addr>(0x57df90));
        if (!film) return false;
        call(film->handler, {at(behind), u(key), uint32_t(Note::Key), 0});
        return true;
    }

    bool can_place(sim::Game& g, int32_t x, int32_t y, bool commits, bool is_cell, int32_t view_x, int32_t view_y) override {
        return thiscall(0x489180, at(&g), {u(x), u(y), commits, is_cell, u(view_x), u(view_y)}) != 0;     // src/game/fixes.cpp and widescreen.cpp have hooks here
    }
    bool lies_on_dough(sim::Game& g, sim::Sprite& s, sim::Point p) override {
        return thiscall(0x53d720, at(&s), {u(p.x), u(p.y), static_cast<sim::Picture&>(g.pizza_view()).data().value}) != 0;     // so has widescreen.cpp here
    }
    int32_t extra_width() override { return game::extra_pizza_width(); }
    uint8_t& shows_ingredient() override { return ref<uint8_t>(0x57c5e4); }
    uint8_t& hides_ingredient() override { return ref<uint8_t>(0x57c5e5); }
    uint8_t& ingredient_fits() override { return ref<uint8_t>(0x57c5e6); }
    uint8_t& turns_ingredient() override { return ref<uint8_t>(0x563870); }

    int32_t& has_cheats() override { return ref<int32_t>(0x57c5b4); }
    int32_t& cheat_position() override { return ref<int32_t>(0x57c608); }
    bool file_exists(const char* name) override {
        std::error_code ignored;
        const auto file = win32::host_path(name, false);
        return !file.empty() && std::filesystem::exists(file, ignored);
    }
    void save_picture(sim::Picture& p, const char* file) override { thiscall(0x5377f0, at(&p), {at(sim::program().display.get()), 1, readable(file)}); }
    void beep() override { system(0x55c25c, {0}); }
} g_start;

// ---- the functions -----------------------------------------------------------------------------------------------------------------
sim::Game& game(Call& c) { return ref<sim::Game>(c.r.ecx); }
void show_notice(Call& c) {                                 // (button, format, ...)
    constexpr addr kVsprintf = 0x54f084;
    char* const text = &scratch<char>();
    call(kVsprintf, {at(text), c.args[1], at(&c.args[2])});
    sim::show_notice(ptr<char>(c.args[0]), std::string(text).c_str());
}
constexpr Replacement kFunctions[] = {
    {0x403d90, "start the program", {0x81, 0xec, 0x38, 0x02, 0x00}, [](Call& c) { sim::run_program(); c.r.eax = 0; }, 16, true},
    native<sim::open_archives>(0x404500, "open archives", {0x6a, 0xff, 0x68, 0x56, 0x7c}),
    native<sim::run_window>(kRunWindow, "run window", {0x64, 0xa1, 0x00, 0x00, 0x00}),
    native<sim::run_game>(kRunGame, "run game", {0x6a, 0xff, 0x68, 0xcc, 0x7c}),
    {0x4050e0, "choose defaults", {0x33, 0xc9, 0xb8, 0x68, 0xb7}, [](Call&) { sim::choose_defaults(sim::program().settings); }, 0, true},
    native<sim::close_upper_page>(0x4052a0, "close upper page", {0xa1, 0xf0, 0xc5, 0x57, 0x00}),
    native<sim::run_main_menu>(0x4052c0, "run main menu", {0x8b, 0x0d, 0xd8, 0xc5, 0x57}),
    native<sim::end_drawing>(0x4055d0, "end drawing", {0x8b, 0x0d, 0xe0, 0xc5, 0x57}),
    {kElementSound, "sound of an element", {0x8b, 0x44, 0x24, 0x10, 0x83}, [](Call& c) { sim::play_element_sound(ptr<Window>(c.args[0]), int32_t(c.args[1]), Kind(c.args[2]), c.args[3]); }, 0, true},
    {kGameEvent, "event for the game", {0x6a, 0xff, 0x68, 0xfc, 0x7c}, [](Call& c) { sim::game_event(ptr<Window>(c.args[0]), int32_t(c.args[1]), Note(c.args[2]), c.args[3]); }, 0, true},
    native<sim::create_menu>(0x4067d0, "create menu", {0x6a, 0xff, 0x68, 0x1b, 0x7d}),
    {kShowLoading, "show loading", {0x6a, 0xff, 0x68, 0x3b, 0x7d}, [](Call& c) { sim::show_loading(c.args[0] != 0); }, 0, true},
    native<sim::end_loading>(0x406a60, "end loading", {0x8b, 0x0d, 0xe0, 0xc5, 0x57}),
    native<sim::read_options>(kReadOptions, "read options", {0x57, 0xb9, 0x59, 0x00, 0x00}),
    native<sim::write_options>(0x406cd0, "write options", {0x6a, 0xff, 0x68, 0x78, 0x7d}),
    {0x406d70, "show notice", {0xb8, 0x04, 0x10, 0x00, 0x00}, show_notice, 0, true},
    {kStepGame, "step of the game", {0x8b, 0x0d, 0x70, 0xc6, 0x57}, [](Call& c) { sim::step_game(); c.r.eax = 1; }, 0, true},
    {kDrawGame, "draw the map", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) { c.r.eax = thiscall(kDrawMap, ref<addr>(kGame), {c.args[0]}); }, 0, true}, // src/game hooks both
    {kDrawMap, "draw the map of the game", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) { sim::draw_map_picture(game(c)); c.r.eax = 1; }, 4, true},
    {0x4811b0, "create game", {0x6a, 0xff, 0x68, 0xa6, 0x81}, [](Call& c) { sim::create_game(game(c)); c.r.eax = c.r.ecx; }, 4, true},
    {0x4817a0, "delete game", {0x56, 0x8b, 0xf1, 0xe8, 0x78}, [](Call& c) {
        sim::destroy_game(game(c));
        if (c.args[0] & 1) sim::host().release(&game(c));
        c.r.eax = c.r.ecx;
    }, 4, true},
    {0x488e20, "destroy game", {0x6a, 0xff, 0x68, 0x33, 0x83}, [](Call& c) { sim::destroy_game(game(c)); }, 0, true},
    {kSmallMapEvent, "event of small map", {0x8b, 0x0d, 0x70, 0xc6, 0x57}, [](Call& c) {
        if (sim::Game* const g = g_start.game_slot().get()) sim::small_map_event(*g, ref<Window>(c.args[0]), int32_t(c.args[1]), Note(c.args[2]), c.args[3]);
    }, 0, true},
    {0x481870, "event of small map in game", {0x83, 0xec, 0x10, 0x53, 0x55}, [](Call& c) { sim::small_map_event(game(c), ref<Window>(c.args[0]), int32_t(c.args[1]), Note(c.args[2]), c.args[3]); }, 16, true},
    {0x481d30, "let signs feel the mouse", {0x51, 0x8b, 0x81, 0xac, 0x2d}, [](Call& c) { sim::let_signs_feel(game(c), c.args[0] != 0); }, 4, true},
    {0x481d90, "begin new game", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) { sim::begin_new_game(game(c)); }, 0, true},
};
} // namespace

std::span<const Replacement> start_functions() { return kFunctions; }
void connect_start() {
    sim::set_film_screen_ports(film_screen_ports());
    sim::set_program_ports(g_program);
    sim::set_game_start_ports(g_start);
}
void install_start() {
    connect_start();
    install(kFunctions);
}
} // namespace pc2::port
