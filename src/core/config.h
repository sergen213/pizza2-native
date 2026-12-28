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
    bool save(const std::filesystem::path&, bool only_for_user = false) const;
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

    Backend renderer = Backend::Auto;
    WindowMode window_mode = WindowMode::Borderless;
    int width = 0, height = 0;                    // windowed size; 0 = pick from the desktop
    int display = 0;
    Aspect aspect = Aspect::Original;
    Filter filter = Filter::Nearest;
    Art art = Art::Original;
    bool vsync = true;
    int fps_limit = 0;                            // 0 = uncapped (vsync still applies)
    int background_fps = 30;

    int master_volume = 100, music_volume = 100, effects_volume = 100;
    std::string audio_device;                     // empty = system default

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
    bool launcher_art_hint = true;                // the first page offers the enhanced pictures while they are not installed
    std::string log_level = "info";
    bool overlay = false;

    // A language model that plays computer players against the user (src/llm).
    bool llm = false;
    std::string llm_partner = "server";           // or a program of the user that is started for every decision: "claude", "codex", "command"
    std::string llm_command;                      // for "command": the question goes to its input, the answer comes from its output
    std::string llm_address, llm_model;           // host:port or http://host:port/v1; empty model = the first one of the server
    std::string llm_key;                          // never written to a log; the file is only for the user while there is one
    std::string llm_thinking;                     // none, low, medium, high, ... as the server names it; empty = as the server likes
    std::string llm_players = "all";              // or their numbers: "1, 3"
    int llm_timeout = 120, llm_pause = 5;          // seconds: for an answer, and at least between two requests
    int llm_requests_a_day = -1;                  // of each computer player for one played day; 0 = no limit, -1 = 12 for a server and 6 for a program
    int llm_requests = 0;                         // from start to end of the program; 0 = no limit
    std::string llm_claude_model, llm_codex_model; // of the programs; empty = a small one
    int llm_context = 0;                          // most tokens of one conversation; 0 = automatic
    int llm_parallel = 1;                         // requests at the same time
    bool llm_log = false;                         // requests and answers in the state folder

    static Settings load(const std::filesystem::path&);
    bool save(const std::filesystem::path&) const; // keeps unknown keys already in the file
    void apply_classic();
    void apply_enhanced();
};
} // namespace pc2
