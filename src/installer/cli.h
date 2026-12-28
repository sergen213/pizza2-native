#pragma once
// Command-line installation management, shared by pizza2-native and scripts.
#include <optional>
#include <span>
#include <string>
#include "core/paths.h"

namespace pc2::installer {
enum class ExitCode : int {
    Ok = 0,
    Failed = 1,             // I/O error, or damaged data found while extracting
    Usage = 2,
    NotFound = 3,           // no such file, directory or installation
    BadInstaller = 4,       // not Pizza Connection 2 or not an art pack, incomplete, parts missing, or unsafe names
    NoSpace = 5,
    AlreadyImported = 6,    // or: the player's own art is there and was kept
    Invalid = 7,            // validation found missing or damaged files
    Unsupported = 8,        // files are intact, but this version cannot be run
    Cancelled = 130,
};

// Commands (exactly one):
//   --import-gog SETUP.exe           import; --game-dir DIR chooses the parent directory of the new installation
//   --validate-assets                quick check: every file present, right size, readable
//   --verify-installation            full check: SHA-256 of every file, and whether the version is supported
//   --repair-installation [SETUP]    restore bad files; SETUP defaults to the installer the game was imported from
//   --list-installations             imported, registered and detected installations
//   --install-art FILE.tar           unpack the enhanced pictures into paths.data; asks on a terminal before it replaces the player's own
// Options: --game-dir DIR selects the installation (default: the configured one, else the first imported one);
//   --data-dir DIR replaces paths.data; --config-dir DIR replaces paths.config.
// Returns nullopt without side effects when args contain no command, so that these options can also
// be options of a normal start. args exclude argv[0] and options that only the main program knows; anything else
// unknown next to a command is a usage error. Results go to stdout, progress and errors to stderr. SIGINT and
// SIGTERM cancel cleanly while a command runs.
std::optional<int> run_cli(std::span<const std::string> args, Paths paths = Paths::from_environment());
} // namespace pc2::installer
