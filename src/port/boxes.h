#pragma once
// Boxes and notes, see boxes.cpp.
#include <span>
#include "port/replacement.h"

namespace pc2::port {
std::span<const Replacement> boxes_functions();
} // namespace pc2::port
