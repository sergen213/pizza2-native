#pragma once
#include "core/config.h"
#include "launcher/services.h"

namespace pc2::launcher {
enum class Route {
    Play,   // a usable installation: never show the wizard
    Repair, // the selected installation is there but damaged or unsupported
    Import, // nothing usable on this computer
};

struct Startup {
    Route route = Route::Import;
    std::optional<installer::Installation> installation;
    installer::Validation validation;
    bool switched = false;                  // another installation than the configured one was picked
    std::filesystem::path missing;          // the configured directory, when it no longer exists
};

// Order: configured directory, earlier imports, Steam/GOG/Heroic/Lutris copies. Stores a new choice in
// settings.game_dir; the caller saves.
Startup resolve_startup(const Services&, Settings&);

// The registry entry for a directory, or one made up from the validation when it is not registered.
installer::Installation describe_installation(const Services&, const std::filesystem::path& game_dir, const installer::Validation&);
} // namespace pc2::launcher
