#include "launcher/context.h"
#include <algorithm>

namespace pc2::launcher {
Context::Context(Services s, QObject* parent) : QObject(parent), services(std::move(s)), settings(services.paths.config_file()) {
    Settings chosen = settings.get();
    state = resolve_startup(services, chosen);
    if (chosen.game_dir != settings.get().game_dir) settings.change([&](Settings& v) { v.game_dir = chosen.game_dir; });
}

bool Context::has_art() const {
    std::error_code ec;
    const auto program = std::filesystem::weakly_canonical(services.game_binary, ec).parent_path();
    for (const auto& dir : {services.paths.data / "art", program / "../share/pizza2-native/art"})
        if (std::filesystem::exists(dir / "index.json", ec)) return true;
    return false;
}

bool Context::set_save_dir(const std::filesystem::path& dir) {
    std::error_code ec;
    if (const auto& game = settings.get().game_dir; !game.empty()) {
        const auto original = std::filesystem::weakly_canonical(game, ec), chosen = std::filesystem::weakly_canonical(dir, ec);
        if (std::ranges::mismatch(original, chosen).in1 == original.end()) return false;
    }
    settings.change([&](Settings& s) { s.save_dir = dir; });
    return true;
}

QStringList Context::game_arguments(QStringList arguments) const {
    QStringList all;
    for (const auto& a : services.directory_arguments) all << QString::fromStdString(a);
    return all + arguments;
}

void Context::use_installation(const installer::Installation& installation) {
    settings.change([&](Settings& s) { s.game_dir = installation.game_dir; });
    settings.flush();
    state = {};
    state.installation = installation;
    set_validation(services.installer.validate(installation.game_dir, false));
}

void Context::set_validation(installer::Validation validation) {
    state.validation = std::move(validation);
    state.route = !state.installation ? Route::Import : can_play(state.condition()) ? Route::Play : Route::Repair;
    emit installation_changed();
}
} // namespace pc2::launcher
