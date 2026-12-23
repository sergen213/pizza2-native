#pragma once
#include "core/config.h"
#include "launcher/services.h"

namespace pc2::launcher {
enum class Route {
    Play,   // a usable installation: never show the wizard
    Repair, // the selected installation is there but damaged or unsupported
    Import, // nothing usable on this computer
};

enum class Condition {
    Good,
    Playable,    // used in place, with problems only in files the game starts without
    Damaged,     // files the game needs are missing or changed; an import of ours can be repaired
    Unsupported, // another version of the game
};
Condition condition_of(const installer::Installation&, const installer::Validation&);
inline bool can_play(Condition c) { return c == Condition::Good || c == Condition::Playable; }

struct Startup {
    Route route = Route::Import;
    std::optional<installer::Installation> installation;
    installer::Validation validation;
    Condition condition() const { return installation ? condition_of(*installation, validation) : Condition::Damaged; }
    bool switched = false;                  // another installation than the configured one was picked
    std::filesystem::path missing;          // the configured directory, when it no longer exists
};

// Order: configured directory, earlier imports, Steam/GOG/Heroic/Lutris copies, then an import of ours that needs
// repair. Stores a new choice in settings.game_dir; the caller saves.
Startup resolve_startup(const Services&, Settings&);

// The registry entry for a directory, or one made up from the validation when it is not registered.
installer::Installation describe_installation(const Services&, const std::filesystem::path& game_dir, const installer::Validation&);
} // namespace pc2::launcher
