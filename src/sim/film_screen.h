#pragma once
#include <cstdint>

namespace pc2::sim {
// Films that fill the screen: the opening, the credits, the end of a campaign.
class FilmScreenPorts {
public:
    virtual int32_t& playing() = 0;                                     // until the film ends or the user does not want it
    virtual uint32_t& film_window() = 0;                                // others look here whether a film plays; 0: none
    virtual uint32_t handler() = 0;                                     // of windows, it calls film_event()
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
