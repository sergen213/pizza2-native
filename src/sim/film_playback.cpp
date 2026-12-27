// Shows the frames of a film in a window.
#include "sim/film_playback.h"

namespace pc2::sim {
void show_next_frame(FilmPlayback& p, FilmFrames& frames) {
    if (p.paused) return;
    OpenFilm& film = *p.film;
    frames.decode(film);
    frames.show(film, p.doubled);
    if (film.number != film.frames) return frames.advance(film);
    if (p.loops) return frames.rewind(film);
    p.stopped = 1;                      // the last frame stays
    frames.ended();
}
} // namespace pc2::sim
