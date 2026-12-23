#pragma once
#include <filesystem>
#include <map>
#include <string>
#include <string_view>

namespace pc2 {
// Flat "section.key" -> value store in INI form. Unknown keys survive a load/save round trip, a damaged
// line is dropped with a warning, and save() replaces the file atomically. Both the launcher and the game
// use the typed Settings below; add new options there, never as ad-hoc string keys.
class IniFile {
public:
    bool load(const std::filesystem::path&);
    bool save(const std::filesystem::path&) const;
    std::string get(std::string_view key, std::string_view fallback = {}) const;
    void set(std::string_view key, std::string value) { values_[std::string(key)] = std::move(value); }
private:
    std::map<std::string, std::string, std::less<>> values_;
};

enum class Backend { Auto, Vulkan, OpenGL };
enum class WindowMode { Windowed, Borderless, Fullscreen };
enum class Aspect { Original, Wide };            // Original = pillarboxed 4:3; Wide = fill any aspect ratio, never stretched
enum class Filter { Nearest, Smooth, Integer };
enum class Art { Original, Enhanced };

struct Settings {
    std::filesystem::path game_dir;               // imported or user-selected installation
    std::filesystem::path save_dir;               // empty = Paths::saves()
    std::string language;                         // empty = whatever the installation ships

    Backend renderer = Backend::Auto;
    WindowMode window_mode = WindowMode::Borderless;
    int width = 0, height = 0;                    // windowed size; 0 = pick from the desktop
    int display = 0;
    Aspect aspect = Aspect::Original;
    Filter filter = Filter::Nearest;
    Art art = Art::Original;
    double ui_scale = 1.0;
    bool vsync = true;
    int fps_limit = 0;                            // 0 = uncapped (vsync still applies)
    int background_fps = 30;

    int master_volume = 100, music_volume = 100, effects_volume = 100;
    std::string audio_device;                     // empty = system default

    bool hardware_cursor = true;
    double mouse_sensitivity = 1.0;
    bool edge_scroll = false;                     // also enables W A S D; not in the original
    int scroll_speed = 100;                       // percent
    bool controller = false;

    bool skip_intro = false;
    bool speed_keys = false;                      // number-row speed multipliers, off in Classic
    int autosave_minutes = 0;
    bool skip_launcher = false;
    std::string launcher_language;                // "en", "de", "tr"; empty = desktop locale
    std::string launcher_theme;                   // "light", "dark"; empty = follow the desktop
    std::string log_level = "info";
    bool overlay = false;

    static Settings load(const std::filesystem::path&);
    bool save(const std::filesystem::path&) const; // keeps unknown keys already in the file
    void apply_classic();
    void apply_enhanced();
};
} // namespace pc2
