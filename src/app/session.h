#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include "app/frame_store.h"
#include "core/config.h"
#include "core/paths.h"
#include "win32/host.h"

namespace pc2::app {
struct SessionOptions {
    Settings settings;
    Paths paths;
    std::filesystem::path save_dir;
    int screen_width = 800, screen_height = 600;
    std::filesystem::path art_dir;                 // replacement art, used when settings.art is Enhanced
    std::function<void()> picture_ready;           // the high-resolution mirror has something new; any thread
};
// Starts the game. One session per process.
bool start_game(const SessionOptions&, win32::Host&, std::string& error);

// Its parts. The tests start the original program with them (tests/original).
constexpr uint32_t kStackBytes = 0x100000;
bool open_system(const SessionOptions&, win32::Host&, std::string& error);              // files, window, sound
bool connect_game(const SessionOptions&, bool native_code, std::string& error);         // to its data, and native functions to their numbers
} // namespace pc2::app
