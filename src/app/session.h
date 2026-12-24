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
    bool native_code = true;                       // false: only the original's functions, to compare with
};
// Loads the user's executable and starts it. One session per process.
bool start_game(const SessionOptions&, win32::Host&, std::string& error);
} // namespace pc2::app
