#pragma once
#include <filesystem>
#include <string_view>

namespace pc2 {
// Replaces path with data so that a crash or power loss leaves either the old or the new content, never a mix.
// Creates parent directories. A symlink at path is followed, so a linked config file stays a link.
bool write_file_atomic(const std::filesystem::path& path, std::string_view data);
} // namespace pc2
