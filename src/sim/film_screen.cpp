#include "sim/film_screen.h"
#include "sim/sound.h"

namespace pc2::sim {
namespace {
FilmScreenPorts* g_ports = nullptr;
constexpr int32_t kFilm = 100;                                          // the element
enum Event : uint32_t { KeyPressed = 0x0e, Clicked = 0x11, FilmEnded = 0x13, RightClicked = 0x16, Released = 0x1b, WindowCloses = 0x1e, WindowOpens = 0x1f };
} // namespace
void set_film_screen_ports(FilmScreenPorts& p) { g_ports = &p; }

void play_film(uint32_t window_behind, const char* file) {
    FilmScreenPorts& p = *g_ports;
    p.playing() = 1;
    const uint32_t black = p.black_picture(), number = p.open_window(), window = p.window(number);
    p.film_window() = window;
    p.add_film(window, kFilm, 0, 0, file);
    p.start_film(window, kFilm);
    if (window_behind) p.hide(p.number(window_behind));
    p.set_background(black);
    p.run_windows();                                                    // the screen is black once before the film appears
    p.drop_background();
    p.sound().stop_music();
    p.show(number);
    while (p.playing()) {
        p.run_windows();
        p.nap();
        if (p.program_ends()) break;
    }
    p.film_window() = 0;
    p.close(window);
    if (window_behind) p.show(p.number(window_behind));
    p.sound().choose_music();
}
void play_defeat(uint32_t window) {
    FilmScreenPorts& p = *g_ports;
    p.playing() = 1;
    p.sound().stop_music();
    p.sound().stop_statement();
    p.add_film(window, kFilm, 0, 100, "lost_s.bik");
    p.start_film(window, kFilm);
}
void film_event(uint32_t, uint32_t, uint32_t event) {
    FilmScreenPorts& p = *g_ports;
    switch (event) {
    case KeyPressed: case Clicked: case FilmEnded: case RightClicked: case Released:
        p.playing() = 0;
        break;
    case WindowCloses:
        p.sound().choose_music();
        p.show_pointer(true);
        break;
    case WindowOpens:
        p.sound().stop_music();
        p.show_pointer(false);
        break;
    default: break;
    }
}
} // namespace pc2::sim
