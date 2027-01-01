#pragma once
#include <functional>
#include "core/paths.h"
#include "installer/art_pack.h"
#include "installer/installer.h"

namespace pc2::launcher {
// The installer functions as values, so tests can run every wizard state without a GOG installer.
struct InstallerApi {
    std::function<installer::InstallerInfo(const std::filesystem::path& setup_exe)> inspect;
    std::function<installer::Result(const Paths&, const std::filesystem::path& setup_exe, const std::filesystem::path& destination_root, const installer::ProgressFn&, const std::atomic<bool>& cancel)> import_gog;
    std::function<installer::Result(const Paths&, const installer::Installation&, const std::filesystem::path& setup_exe, const installer::ProgressFn&, const std::atomic<bool>& cancel)> repair;
    std::function<installer::Validation(const Paths&, const std::filesystem::path& game_dir, bool full_hash)> validate;
    std::function<std::vector<installer::Installation>(const Paths&)> list_installations;
    std::function<std::vector<installer::Installation>()> detect_external;
    std::function<installer::Result(const Paths&, const std::filesystem::path& game_dir)> register_directory;
};

// Where the enhanced pictures come from. A test has a local https server and gives its address in `pack` and its certificate in `certificates`; the
// program has no option for either, and there is no way at all to download without https.
struct ArtSource {
    installer::ArtPack pack = installer::kArtPack;
    std::vector<std::filesystem::path> folders;     // where the player may have put the file himself
    std::filesystem::path certificates;             // authorities instead of those of this computer; empty except in tests
};

struct Services {
    Paths paths;
    InstallerApi installer;
    std::filesystem::path game_binary; // pizza2-native
    std::vector<std::string> directory_arguments; // --config-dir and --data-dir as given to the launcher; for every run of the game
    ArtSource art{};
};
} // namespace pc2::launcher
