#pragma once
#include "port/replacement.h"

namespace pc2::port {
// Used by install_missions() and by the comparison tests.
std::span<const Replacement> missions_functions();
} // namespace pc2::port
