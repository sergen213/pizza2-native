// Films that fill the screen.
#include "sim/film_screen.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/picture.h"
#include "sim/sound.h"
#include "sim/window_ports.h"

namespace pc2::sim {
namespace {
FilmScreenPorts* g_ports = nullptr;
constexpr int32_t kFilm = 100;                                          // the element
enum Event : uint32_t { KeyPressed = 0x0e, Clicked = 0x11, FilmEnded = 0x13, RightClicked = 0x16, Released = 0x1b, WindowCloses = 0x1e, WindowOpens = 0x1f };
} // namespace
void set_film_screen_ports(FilmScreenPorts& p) { g_ports = &p; }

namespace {
void start(gui::Window& w, int32_t y, const char* file) {
    w.add_film(kFilm, 0, y, file, true);
    w.tell(kFilm, gui::Kind::Picture, gui::Message::StartFilm);
}
} // namespace
void play_film(uint32_t window_behind, const char* file) {
    FilmScreenPorts& p = *g_ports;
    gui::MenuSystem& menu = window_ports().menu();
    Sound& sound = window_ports().sound();
    const int32_t behind = window_behind ? from_address<gui::Window>(window_behind)->number : 0;
    p.playing() = 1;
    Picture* const black = new_picture(800, 600, 0x10);
    black->clear();
    const auto number = int32_t(menu.open(0, 100, from_address<char>(gui::ports().share_text("clipsprite.spr")), p.handler())); // hidden at first
    gui::Window* const window = menu.find(number);
    p.film_window() = address_of(window);
    start(*window, 0, file);
    if (window_behind) menu.hide(behind);
    menu.set_background(black);
    p.run_windows();                                                    // the screen is black once before the film appears
    menu.drop_background();
    sound.stop_music();
    menu.show(number);
    while (p.playing()) {
        p.run_windows();
        p.nap();
        if (p.program_ends()) break;
    }
    p.film_window() = 0;
    menu.close(window);
    if (window_behind) menu.show(behind);
    sound.choose_music();
}
void play_defeat(uint32_t window) {
    g_ports->playing() = 1;
    window_ports().sound().stop_music();
    window_ports().sound().stop_statement();
    start(*from_address<gui::Window>(window), 100, "lost_s.bik");
}
void film_event(uint32_t, uint32_t, uint32_t event) {
    FilmScreenPorts& p = *g_ports;
    switch (event) {
    case KeyPressed: case Clicked: case FilmEnded: case RightClicked: case Released:
        p.playing() = 0;
        break;
    case WindowCloses:
        window_ports().sound().choose_music();
        p.show_pointer(true);
        break;
    case WindowOpens:
        window_ports().sound().stop_music();
        p.show_pointer(false);
        break;
    default: break;
    }
}
} // namespace pc2::sim
