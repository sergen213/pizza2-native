#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <vector>
#include "core/config.h"
#include "core/paths.h"

namespace pc2::app {
struct CommandLine {
    bool help = false, version = false, launcher = false, self_test = false, benchmark = false, safe_mode = false, headless = false, diagnostics = false, without_program = false;
    std::filesystem::path self_test_json, export_diagnostics, script, output_dir;
    int benchmark_seconds = 20;
    std::vector<std::string> installer_args; // --import-gog and friends, passed on unchanged
    std::string error;
};
// Settings come from the configuration file first; command-line options override them for this run only.
CommandLine parse(int argc, char** argv, Paths&, Settings&);
extern const char* const kHelp;
} // namespace pc2::app
