#pragma once
#include "port/replacement.h"

namespace pc2::port {
// What install_company() puts in place, also those that stay original for speed.
std::span<const Replacement> company_functions();
} // namespace pc2::port
