#include "launcher/startup.h"
#include <algorithm>

namespace fs = std::filesystem;
namespace pc2::launcher {
Condition condition_of(const installer::Installation& i, const installer::Validation& v) {
    const bool required = std::ranges::any_of(v.issues, &installer::ValidationIssue::required);
    // An executable that is missing or changed has no known version, so an import is judged by its files first.
    if (i.managed ? !v.issues.empty() : required && v.version.exe_sha256.empty()) return Condition::Damaged;
    if (!v.version.supported) return Condition::Unsupported;
    if (required) return Condition::Damaged;
    return v.issues.empty() ? Condition::Good : Condition::Playable;
}

installer::Installation describe_installation(const Services& services, const fs::path& dir, const installer::Validation& validation) {
    std::error_code ec;
    for (auto& known : services.installer.list_installations(services.paths))
        if (known.game_dir == dir || fs::equivalent(known.game_dir, dir, ec)) return known;
    installer::Installation result;
    result.game_dir = dir;
    result.version = validation.version;
    return result;
}

Startup resolve_startup(const Services& services, Settings& settings) {
    Startup out;
    std::error_code ec;
    if (!settings.game_dir.empty()) {
        if (fs::is_directory(settings.game_dir, ec)) {
            out.validation = services.installer.validate(services.paths, settings.game_dir, false);
            out.installation = describe_installation(services, settings.game_dir, out.validation);
            out.route = can_play(out.condition()) ? Route::Play : Route::Repair;
            return out;
        }
        out.missing = settings.game_dir;
    }
    std::optional<std::pair<installer::Installation, installer::Validation>> damaged;
    const auto pick = [&](installer::Installation candidate) {
        auto validation = services.installer.validate(services.paths, candidate.game_dir, false);
        const Condition condition = condition_of(candidate, validation);
        if (!can_play(condition)) {
            if (condition == Condition::Damaged && candidate.managed && !damaged) damaged = {std::move(candidate), std::move(validation)};
            return false;
        }
        out.validation = std::move(validation);
        settings.game_dir = candidate.game_dir;
        out.installation = std::move(candidate);
        out.route = Route::Play;
        out.switched = true;
        return true;
    };
    for (auto& known : services.installer.list_installations(services.paths))
        if (pick(std::move(known))) return out;
    for (const auto& found : services.installer.detect_external()) {
        auto registered = services.installer.register_directory(services.paths, found.game_dir);
        if (registered && registered.installation && pick(std::move(*registered.installation))) return out;
    }
    if (damaged) {
        settings.game_dir = damaged->first.game_dir;
        std::tie(out.installation, out.validation) = std::move(*damaged);
        out.route = Route::Repair;
    }
    return out;
}
} // namespace pc2::launcher
