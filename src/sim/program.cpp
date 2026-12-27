// The start of the program, its menu system and its settings.
#include "sim/program.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <utility>
#include "sim/archives.h"
#include "sim/employee.h"
#include "sim/film_screen.h"
#include "sim/gui_menu.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/list.h"
#include "sim/names.h"
#include "sim/picture.h"
#include "sim/portraits.h"
#include "sim/sound.h"
#include "sim/sprite_library.h"
#include "sim/surface.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
ProgramPorts* g_ports = nullptr;
constexpr Size kScreen{800, 600};
constexpr uint32_t kSoundBytes = 0x264;
constexpr int32_t kProgressBar = 0x3f7;                 // elements of the loading window
constexpr int32_t kNoticeText = 0x3e9, kNoticeButton = 0x3f8, kNoticeBar = 0x3f9, kNoticePercent = 0x3fa;

template <class T> T* allocate(uint32_t bytes = sizeof(T)) { return static_cast<T*>(host().allocate(bytes)); }
template <class T> void destroy(Ptr<T>& p) {
    g_ports->destroy(reinterpret_cast<Object*>(p.get()));   // some of them are not declared as an Object
    p = nullptr;
}
int32_t draw(int32_t low, int32_t high) { return int32_t(random().in_range(low, uint32_t(high))); }
void seed_random() { host().random_state() = gui::ports().milliseconds(); }     // of this thread

SpriteLibrary* new_library(Archives& files) {
    constexpr uint32_t kBytes = 0x2f890;
    auto* const l = allocate<SpriteLibrary>(kBytes);
    l->create(files);
    l->vtable() = host().vtable(Class::SpriteLibrary);
    return l;
}
} // namespace

void set_program_ports(ProgramPorts& p) { g_ports = &p; }
ProgramState& program() { return g_ports->state(); }

// ---- start and end -----------------------------------------------------------------------------------------------------
void open_archives() {
    struct Directory { const char* path; const char* type; };
    const auto open = [](std::initializer_list<Directory> directories, std::initializer_list<const char*> files) {
        auto* const a = allocate<Archives>();
        a->create();
        a->files_first = 0;
        for (const Directory& d : directories) a->set_directory(d.path, d.type);
        // one that is missing does no harm. The original also looked on the CD
        for (const char* const f : files) a->add_file((std::string(g_ports->directory()) + f).c_str());
        return a;
    };
    ProgramState& s = program();
    s.files = open({{"sprites\\", "spr"}, {"sprites\\", "ani"}, {"fonts\\", "fnt"}, {"pictures\\", "tga"}, {"pictures\\", "pcx"}, {"daten\\", "tab"},
        {"daten\\", "ini"}, {"daten\\", "bin"},
                    {"movies\\", "bik"}, {"update\\", "txt"}},
                   {"resources\\update.pak", "resources\\main.pak", "resources\\movie.pak"});
    s.files->add_resource("SpriteResource");
    s.map_files = open({{"Isodaten\\Sprites\\", "spr"}, {"Isodaten\\Anims\\", "ani"}, {"Backgrounds\\", "pcx"}, {"Backgrounds\\", "tga"},
        {"Isokarten\\", "iso"}, {"Isodaten\\", "db"}, {"Isodaten\\", "idx"}},
                       {"resources\\iso.pak"});
}
void create_menu() {
    ProgramState& s = program();
    destroy(s.menu);
    s.menu = allocate<gui::MenuSystem>();
    gui::MenuSystem& m = *s.menu;
    m.create(*s.display, s.window, *s.files, kScreen);
    m.handler = g_ports->game_event();
    m.sound_function = g_ports->element_sound();
    m.tooltip->set_font("f_8");
    m.hint_x = 0;
    m.hint_y = 32;
    m.box.font = g_ports->keep("default_font");
    m.box.button_colour = 0x808080;
    m.box.button_hover_colour = m.box.text_colour = 0xffffff;
    m.box.button_active_colour = 0xff0000;
    m.box.background[0] = 0x800000;                     // a gradient
    m.box.background[1] = 0x80;
    m.box.cancel = g_ports->keep("Abbruch");
    m.box.ok = g_ports->keep("Ok");
}
void end_drawing() {
    ProgramState& s = program();
    destroy(s.menu);
    destroy(s.portraits);
    destroy(s.display);
    if (s.sound) {
        s.sound->destroy();
        host().release(s.sound.get());
        s.sound = nullptr;
    }
}
void run_window() {
    ProgramState& s = program();
    s.window_thread = host().thread_id();
    s.window = g_ports->open_window();
    if (!s.window) {
        shared(s.window_ends) = shared(s.window_is_ready) = 1;
        return;
    }
    s.sound = allocate<Sound>(kSoundBytes);
    s.sound->create();
    s.sound->turn(true);
    s.display = allocate<Surface>(Surface::kBytes);
    s.display->vtable() = host().vtable(Class::Surface);
    s.display->create_for_screen(s.window);
    create_menu();
    s.portraits = g_ports->create_portraits(*s.display, *s.files);
    shared(s.window_is_ready) = 1;
    seed_random();
    while (!shared(s.window_ends) && g_ports->handle_message()) {}
    g_ports->close_window();
}
void run_program() {
    seed_random();
    g_ports->begin();
    g_ports->read_options();
    g_ports->create_folders();
    open_archives();
    g_ports->load_texts();

    ProgramState& s = program();
    s.window_ends = 0;
    g_ports->start_window_thread();
    while (!shared(s.window_is_ready)) g_ports->wait_for_window();

    constexpr const char* kOpenings[] = {"intro_bombe_s.bik", "intro_feuer_s.bik", "intro_haw_s.bik", "intro_money_s.bik", "intro_nix_s.bik",
        "intro_pistole_s.bik", "intro_pizza_s.bik"};
    if (g_ports->plays_opening()) play_film(0, "s2000_s.bik");
    const char* const opening = kOpenings[random().below(std::size(kOpenings))];
    if (g_ports->plays_opening()) play_film(0, opening);

    s.is_busy = 1;
    s.menu->set_background(new_picture(*s.display, *s.files, "Pe_loading.tga"));
    g_ports->show_loading(false);
    s.library = new_library(*s.map_files);
    if (g_ports->program_ends()) return end_drawing();
    s.library->load();
    if (g_ports->program_ends()) return end_drawing();
    s.library->detail() = uint8_t(s.options.map_detail);
    s.is_busy = 0;
    end_loading();

    char file[260];
    std::snprintf(file, sizeof file, "Names_%s.txt", g_ports->language());
    s.names = load_names(*s.files, file);
    run_main_menu();
    shared(s.window_ends) = 1;
    write_options();
    g_ports->destroy(reinterpret_cast<Object*>(s.files.get()));    // the pointers stay: other threads still run
    g_ports->destroy(reinterpret_cast<Object*>(s.map_files.get()));
    g_ports->end();
}

// ---- main menu ---------------------------------------------------------------------------------------------------------
namespace {
void read_campaign_cities(List& to) {
    constexpr uint32_t kBytes = 0x20;
    Archives& files = *program().files;
    OpenFile* const f = files.open("mission.txt");
    char line[256];
    while (files.read_line(line, sizeof line, *f) != -1 && line[0]) {
        char* const name = allocate<char>(kBytes);
        name[std::string_view(line).copy(name, kBytes - 1)] = 0;
        to.add(name);
    }
    files.close(*f);
}
} // namespace

void close_upper_page() {
    ProgramState& s = program();
    if (s.upper_page) s.menu->close(s.upper_page.get());
    s.upper_page = nullptr;
}
void run_main_menu() {
    ProgramState& state = program();
    read_campaign_cities(state.campaign_cities);
    state.upper_page = nullptr;
    gui::Window* window = nullptr;
    const auto close = [&] { if (window) state.menu->close(std::exchange(window, nullptr)); };
    const auto show = [&](gui::Window& w) {
        state.menu->show(w.number);
        state.next_page = MenuPage::Same;
    };
    while (!g_ports->wait_in_main_menu()) {
        const MenuPage next = state.next_page;
        if (next != MenuPage::Same) state.page = next;
        switch (next) {
        case MenuPage::Main:
            choose_defaults(state.settings);
            [[fallthrough]];
        case MenuPage::Campaigns: case MenuPage::FreeGame: case MenuPage::Character:
            close();
            window = open_menu_page(next);
            show(*window);
            break;
        case MenuPage::LoadGame: case MenuPage::Options:
            if (state.upper_page) break;                    // until it is closed
            state.upper_page = open_menu_page(next);
            show(*state.upper_page);
            break;
        case MenuPage::Play:                            // the game decides what comes afterwards
            close();
            state.game_is_left = 0;
            g_ports->run_game();
            state.game_is_left = 0;
            break;
        case MenuPage::PlaySavedGame:
            close_upper_page();
            close();
            state.menu->run_once(true);
            if (state.settings.saved_game[0]) g_ports->run_game();
            break;
        case MenuPage::Nothing:
            close();
            state.next_page = MenuPage::Same;
            break;
        case MenuPage::Same: break;
        }
        state.menu->run_once(true);
    }
    end_drawing();
    g_ports->destroy(reinterpret_cast<Object*>(state.names.get()));
    destroy(state.library);
}

// ---- settings of a new game ----------------------------------------------------------------------------------------------
void choose_defaults(GameSettings& to) {
    ProgramState& s = program();
    constexpr int32_t kLast = 7;                        // logo or colour
    for (int32_t i = 0; i <= kLast; ++i) s.logos[i] = s.colours[i] = i;
    constexpr int32_t kFewestSwaps = 10, kMostSwaps = 25;
    for (int32_t left = draw(kFewestSwaps, kMostSwaps); left > 0; --left)
        for (int32_t* const all : {s.logos, s.colours}) {
            const int32_t a = draw(0, kLast), b = draw(0, kLast);
            std::swap(all[a], all[b]);
        }
    to = {};
    to.companies[0].takes_part = 1;
    for (int32_t i = 1; i < GameSettings::kCompanies; ++i) {
        CompanyChoice& c = to.companies[i];
        c.look = draw(0, 1);
        for (int32_t part = 0; part < Portraits::kParts; ++part) c.portrait[part] = draw(0, g_ports->portrait_count(part) - 1);
        c.logo = s.logos[i];
        c.colour = s.colours[i];
        c.money = 100;
        s.names->full_name(c.look, c.player_name, " ");
        std::snprintf(c.company_name, sizeof c.company_name, "%s", phrases::kCompanyNames[draw(0, phrases::kCompanyNames.count - 1)]);
    }
    to.companies[1].takes_part = 1;
}

// ---- options -----------------------------------------------------------------------------------------------------------
void UserOptions::set_defaults() {
    autosave_minutes = 5;
    autosave_files = 4;
    next_autosave = minutes_since_save = 0;
    look = draw(0, 1);
    for (int32_t part = 0; part < Portraits::kParts; ++part) portrait[part] = draw(0, g_ports->portrait_count(part) - 1);
    population = 250;
    for (int32_t& g : goals) g = -1;
    play_time = 11;
    has_missions = has_start_headquarters = has_most_headquarters = 1;
    rivals_have_restaurants = 0;
    map_detail = 3;
    most_headquarters = 6;
    for (int32_t i = 0; i < kRivals; ++i) {
        rival_money[i] = 100;
        rival_talent[i] = 0;
        rival_takes_part[i] = i < 2;
    }
}
void read_options() {
    ProgramState& s = program();
    s.options = {};
    const bool found = g_ports->read_setting("Options", &s.options, sizeof s.options) != 0;
    g_ports->read_setting("Sound", &s.sound_options, sizeof s.sound_options);
    if (!found) s.options.set_defaults();
}
void write_options() {
    ProgramState& s = program();
    s.options.version = UserOptions::kVersion;
    g_ports->write_setting("Options", &s.options, sizeof s.options);
    g_ports->write_setting("Sound", &s.sound_options, sizeof s.sound_options);
}

// ---- "please wait" -----------------------------------------------------------------------------------------------------
void show_loading(bool grey) {
    ProgramState& s = program();
    if (grey) {
        constexpr int32_t kTwoBytes = 2;
        Picture* const picture = new_picture(kScreen.width, kScreen.height, kTwoBytes);
        s.menu->take_screen(*picture);
        auto* const pixels = reinterpret_cast<uint16_t*>(picture->data().get());
        for (int32_t i = 0; i < kScreen.width * kScreen.height; ++i) {
            const uint32_t p = pixels[i], red = p >> 8 & 0xf8, green = p >> 3 & 0xfc, blue = p << 3 & 0xf8;
            const auto light = uint8_t((red + 3 * blue + 6 * green) / 10);  // red and blue are exchanged by mistake
            pixels[i] = to_16_bits(light, light, light);
        }
        s.menu->set_background(picture);
    }
    s.loading_window = open_loading_window();
    s.menu->show(s.loading_window->number);
    s.menu->modal = s.loading_window;
    s.menu->run_once(false);
}
void end_loading() {
    ProgramState& s = program();
    s.menu->set_background(nullptr);
    s.menu->modal = {};
    s.menu->close(s.loading_window.get());
}
void begin_loading_progress(int32_t last) { program().loading_window->set_range(kProgressBar, 0, last, false); }
void show_loading_progress(int32_t now) {
    ProgramState& s = program();
    s.loading_window->set_value(kProgressBar, now);
    s.menu->run_once(false);
}
void show_notice(const char* button, const char* text) {
    ProgramState& s = program();
    s.loading_window = open_notice();
    gui::Window& w = *s.loading_window;
    w.tell(kNoticeButton, gui::Kind::TextButton, gui::Message::SetText, 0, gui::ports().share_text(button));
    w.tell(kNoticeText, gui::Kind::Text, gui::Message::SetText, 0, gui::ports().share_text(text));
    w.hide_now(kNoticeBar);
    w.hide_now(kNoticePercent);
    s.notice_is_read = 0;
    s.menu->show(w.number);
    s.menu->modal = &w;
    while (!s.notice_is_read && !gui::ports().is_ending()) {
        s.menu->run_once(false);
        constexpr uint32_t kPauseMs = 10;
        gui::ports().wait_for_input(kPauseMs);
    }
    s.menu->modal = {};
    s.menu->close(&w);
    s.loading_window = nullptr;
}
} // namespace pc2::sim
