#pragma once
// Replays recorded input against the running game and saves exact guest pictures. One command per line:
//   wait MS | move X Y | down|up|click|dblclick X Y [left|right] | drag X0 Y0 X1 Y1 MS [left|right] | key NAME | hold KEY MS | text STRING
//   stable MS TIMEOUT (picture unchanged for MS) | change TIMEOUT | shot FILE.png | mark TEXT | clock | quit
//   chord Left Ctrl-style: chord Ctrl S | wait_clock SEASON QUARTER SECONDS | copy GUEST_PATH FILE | wait_exit SECONDS
//   wait_films (skips the start films) | wait_screen ID | wait_game (a city is loaded)
// scripts/path-to-script.py converts the reference click paths in scripts/reference/paths to this form.
#include <filesystem>
#include <functional>
#include <string>
#include "app/frame_store.h"

namespace pc2::app {
struct ScriptResult { bool ok = false; std::string error; };
// save_window, when set, additionally receives "window FILE.png" requests (the composed window).
ScriptResult run_script(const std::filesystem::path& file, const std::filesystem::path& output_dir, FrameStore&, const std::function<bool(const std::filesystem::path&)>& save_window);
// The game moved the pointer (Host::warp_mouse); later relative motion starts there.
void script_pointer_warped(int x, int y);
bool save_picture(const Picture&, const std::filesystem::path&);
} // namespace pc2::app
