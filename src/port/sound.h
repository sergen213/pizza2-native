#pragma once
// Sound, see sound.cpp.
#include <span>
#include "sim/sound.h"

namespace pc2::port {
struct Replacement;
sim::SoundPorts& sound_ports();
std::span<const Replacement> sound_functions();
} // namespace pc2::port
