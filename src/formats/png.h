#pragma once
#include <filesystem>
#include "formats/sprite.h"

namespace pc2::formats {
// Writes 8-bit RGBA. Empty images are rejected, PNG cannot hold them.
bool write_png(const std::filesystem::path&, const Image&, std::string& error);
} // namespace pc2::formats
