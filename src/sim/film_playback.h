#pragma once
#include "sim/object.h"

namespace pc2::sim {
// What the game sees of an open film.
struct OpenFilm {
    int32_t width, height;
    int32_t frames, number;             // the number, from 1, belongs to the frame that comes next
};
// The state of a film in a window.
struct FilmPlayback {
    Ptr<OpenFilm> film;
    uint32_t sound;                     // 0: the films have their own (src/port/films.cpp)
    uint32_t unused;                    // no code touches it
    int32_t stopped;                    // not started yet, or at its end
    int32_t loops;
    int32_t paused;
    int32_t doubled;                    // twice as wide and high
};
static_assert(sizeof(FilmPlayback) == 0x1c);

class FilmFrames {
public:
    virtual void decode(OpenFilm&) = 0;
    virtual void show(OpenFilm&, bool doubled) = 0;     // puts the decoded frame into the window's picture
    virtual void advance(OpenFilm&) = 0;                // to the next frame
    virtual void rewind(OpenFilm&) = 0;                 // to the first one
    virtual void ended() = 0;                           // tells the window
protected:
    ~FilmFrames() = default;
};
void show_next_frame(FilmPlayback&, FilmFrames&);
} // namespace pc2::sim
