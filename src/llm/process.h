#pragma once
#include <atomic>
#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

namespace pc2::llm {
struct Ran {
    enum class End { Exited, NotStarted, Timeout, Cancelled, TooLong } end = End::Exited;
    int code = 0;                               // when it exited; 128 and more: by a signal
    std::string out, err;
};
// Runs a program without a shell and ends it together with everything that it started, at the latest within half a second after the time is up or
// `cancelled` is set. Only a child that leaves the process group escapes.
Ran run(const std::vector<std::string>& command, const std::string& input, const std::filesystem::path& folder, const std::vector<std::string>& environment,
        std::chrono::milliseconds timeout, const std::atomic<bool>& cancelled);

// PATH, and where programs for one user are usually installed: a desktop often starts others with a shorter PATH than a terminal. Empty: not found.
std::filesystem::path find_program(const std::string& name);
// The environment of the game without what belongs to its AppImage and to Qt, as NAME=value.
std::vector<std::string> environment_for(const std::filesystem::path& program);
// Words of a command line; quotes keep blanks together. Nothing else is special.
std::vector<std::string> words_of(std::string_view);
} // namespace pc2::llm
