#pragma once
#include <span>

namespace pc2::port {
struct Replacement;
std::span<const Replacement> screen_part_functions();
void connect_screen_parts();                // what the native functions need, without installing them
} // namespace pc2::port
