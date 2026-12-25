#pragma once
#include "port/replacement.h"

namespace pc2::port {
// Used by install_rivals() and by the comparison tests.
std::span<const Replacement> rivals_functions();
void install_rivals_ports();    // needs a mapped program; nothing is replaced
} // namespace pc2::port
