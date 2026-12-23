#pragma once
#include <filesystem>
#include <string>

namespace pc2::game {
// Structural check of a saved game: header magic, version range, section directory and end marker (see
// docs/save-compatibility.md). The original loader checks less and frees the running game before it notices.
bool check_save(const std::filesystem::path&, std::string& why);
} // namespace pc2::game
