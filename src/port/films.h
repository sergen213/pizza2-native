#pragma once
#include <span>

namespace pc2::sim { class FilmScreenPorts; }
namespace pc2::port {
struct Replacement;
sim::FilmScreenPorts& film_screen_ports();
std::span<const Replacement> film_functions();
// The film library, in the place of binkw32.dll: the program imports its functions. Call it before the program is loaded.
void provide_films();
} // namespace pc2::port
