#pragma once
#include <cstdint>

namespace pc2::sim {
struct Sound;
// Films that fill the screen: the opening, the credits, the end of a campaign.
class FilmScreenPorts {
public:
    virtual Sound& sound() = 0;
    virtual int32_t& playing() = 0;                                     // until the film ends or the user does not want it
    virtual uint32_t& film_window() = 0;                                // others look here whether a film plays; 0: none
    virtual uint32_t black_picture() = 0;                               // as large as the screen
    virtual uint32_t open_window() = 0;                                 // hidden, its events go to film_event(); returns its number
    virtual uint32_t window(uint32_t number) = 0;
    virtual uint32_t number(uint32_t window) = 0;
    virtual void show(uint32_t number) = 0;
    virtual void hide(uint32_t number) = 0;
    virtual void close(uint32_t window) = 0;
    virtual void add_film(uint32_t window, int32_t id, int32_t x, int32_t y, const char* file) = 0; // twice as large as it is
    virtual void start_film(uint32_t window, int32_t id) = 0;
    virtual void set_background(uint32_t picture) = 0;                  // behind all windows; belongs to them then
    virtual void drop_background() = 0;
    virtual void run_windows() = 0;                                     // input, films, drawing
    virtual void nap() = 0;
    virtual bool program_ends() = 0;
    virtual void show_pointer(bool) = 0;                                // of the mouse
protected:
    ~FilmScreenPorts() = default;
};
void set_film_screen_ports(FilmScreenPorts&);

void play_film(uint32_t window_behind, const char* file);               // 0: nothing behind. Returns when it is over
void play_defeat(uint32_t window);                                      // the film of a lost campaign, in this window
void film_event(uint32_t window, uint32_t id, uint32_t event);
} // namespace pc2::sim
