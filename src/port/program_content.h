#pragma once
#include <cstddef>
#include <string>
#include <vector>
#include "runtime/guest.h"

namespace pc2::port {
// What the game has in its program and in no file: installer::ProgramContent. Set before the program starts.
void set_program_content(std::vector<std::string> texts, const std::string& archive, const std::string& furniture);
const char* placeholder(size_t number);         // of a window's layout: sim::placeholder()
guest::addr& archive_in_program();              // "SpriteResource"; tests set the place where the original has the same bytes
const std::byte* furniture_records();
} // namespace pc2::port
