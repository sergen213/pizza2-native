#include "launcher/context.h"

namespace pc2::launcher {
Context::Context(Services s, QObject* parent) : QObject(parent), services(std::move(s)), settings(services.paths.config_file()) {
    Settings chosen = settings.get();
    state = resolve_startup(services, chosen);
    if (chosen.game_dir != settings.get().game_dir) settings.change([&](Settings& v) { v.game_dir = chosen.game_dir; });
}

void Context::use_installation(const installer::Installation& installation) {
    settings.change([&](Settings& s) { s.game_dir = installation.game_dir; });
    settings.flush();
    state = {};
    state.installation = installation;
    set_validation(services.installer.validate(installation.game_dir, false));
}

void Context::set_validation(installer::Validation validation) {
    state.route = !state.installation ? Route::Import : validation.ok && validation.version.supported ? Route::Play : Route::Repair;
    state.validation = std::move(validation);
    emit installation_changed();
}
} // namespace pc2::launcher
