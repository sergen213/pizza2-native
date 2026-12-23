#pragma once
#include <filesystem>
#include <functional>
#include <string>
#include <vector>
#include "app/display.h"
#include "app/options.h"

namespace pc2::app {
struct TestResult { std::string name, status, reason; double ms = 0; }; // PASS FAIL SKIPPED BLOCKED UNVERIFIED
// Runs the checks that are possible here; prints them and optionally writes JSON. Returns the process exit code.
int self_test(const Settings&, const Paths&, const std::filesystem::path& json);
std::string report(const Settings&, const Paths&);     // no personal paths, no game content
int print_benchmark(const FrameStats&, const std::string& renderer, int w, int h, uint64_t game_presents);
} // namespace pc2::app
