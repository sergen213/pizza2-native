#include "launcher/startup.h"

namespace fs = std::filesystem;
namespace pc2::launcher {
namespace {
bool usable(const installer::Validation& v) { return v.ok && v.version.supported; }
} // namespace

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
            out.validation = services.installer.validate(settings.game_dir, false);
            out.installation = describe_installation(services, settings.game_dir, out.validation);
            out.route = usable(out.validation) ? Route::Play : Route::Repair;
            return out;
        }
        out.missing = settings.game_dir;
    }
    const auto pick = [&](installer::Installation candidate) {
        out.validation = services.installer.validate(candidate.game_dir, false);
        if (!usable(out.validation)) return false;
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
    out.validation = {};
    return out;
}
} // namespace pc2::launcher
