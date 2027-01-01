#include "launcher/context.h"
#include <algorithm>

namespace pc2::launcher {
Context::Context(Services s, QObject* parent) : QObject(parent), services(std::move(s)), settings(services.paths.config_file()), art(services, settings) {
    Settings chosen = settings.get();
    state = resolve_startup(services, chosen);
    if (chosen.game_dir != settings.get().game_dir) settings.change([&](Settings& v) { v.game_dir = chosen.game_dir; });
}

std::optional<uint64_t> free_space(std::filesystem::path dir) {
    std::error_code ec;
    while (!dir.empty() && !std::filesystem::exists(dir, ec) && dir != dir.parent_path()) dir = dir.parent_path();
    const auto info = std::filesystem::space(dir, ec);
    return ec ? std::nullopt : std::optional<uint64_t>(info.available);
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
    set_validation(services.installer.validate(services.paths, installation.game_dir, false));
}

void Context::set_validation(installer::Validation validation) {
    state.validation = std::move(validation);
    state.route = !state.installation ? Route::Import : can_play(state.condition()) ? Route::Play : Route::Repair;
    emit installation_changed();
}
} // namespace pc2::launcher
