#pragma once
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace pc2::win32 {
// Files the game rewrites below "Save" are written to a temporary file and replace the old one when they are closed.
// The check sees the complete temporary file; returning false keeps the old one.
using CommitCheck = bool (*)(const std::string& name /* relative, backslashes */, const std::filesystem::path& file, std::string& why);
void set_commit_check(CommitCheck);
struct FilePlace { int descriptor; uint64_t position; };
std::optional<FilePlace> file_place(uint32_t handle); // of an open file; the descriptor stays its property
void remove_partial_saves(); // leftovers of a killed process
} // namespace pc2::win32
