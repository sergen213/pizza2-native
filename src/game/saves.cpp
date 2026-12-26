// Safe saving and loading around the original code: checks before a load, quick save and quick load, autosave interval.
// File replacement itself is atomic in win32/files.cpp.
#include "game/game.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iterator>
#include <strings.h>
#include "core/atomic_file.h"
#include "core/log.h"
#include "game/internal.h"
#include "game/save_format.h"
#include "sim/rival_mind_state.h"
#include "sim/texts.h"
#include "win32/files.h"
#include "win32/internal.h"

namespace fs = std::filesystem;
namespace pc2::game {
using namespace guest;
namespace {
constexpr int kQuickSlot = 999; // the game numbers its own saves from 0 upwards
constexpr const char* kQuickFile = "save\\games\\save_999.piz";
constexpr addr kLoadError = 0x57cdac, kMenuLoadFile = 0x57bb54, kMenuNext = 0x56386c;

int64_t now_ms() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
std::atomic<int64_t> g_last_pass{0}, g_save_request{0}, g_load_request{0};
bool g_loading = false; // main guest thread: waiting for the system view
addr g_load, g_run_game, g_read_options;
int g_autosave = 0;

// Text for the game's own error windows; kept for the process lifetime because the windows keep the pointer.
addr message(const std::string& why) {
    static const addr text = alloc(256);
    const std::string s = win32::to_cp1252(why).substr(0, 255);
    std::memcpy(ptr(text), s.c_str(), s.size() + 1);
    return text;
}
bool loadable(const char* guest_path, std::string& why) {
    const fs::path file = win32::host_path(guest_path, false);
    if (file.empty()) { why = "the file does not exist"; return false; }
    if (check_save(file, why)) return true;
    log::error(log::Cat::App, "{} was not loaded: {}", file.string(), why);
    return false;
}

// ---- what those remember who decide for computer players: in save_000.piz.minds. The game goes on without it as well. ----
std::string mark_of(const fs::path& save) {              // it belongs to this content only
    std::ifstream in(save, std::ios::binary);
    uint64_t hash = 0xcbf29ce484222325;
    for (char part[65536]; in.read(part, sizeof part), in.gcount() > 0;)
        for (const char c : std::string_view(part, size_t(in.gcount()))) hash = (hash ^ uint8_t(c)) * 0x100000001b3;
    return std::format("of {:016x}\n", hash);
}
fs::path minds_file(const fs::path& save) { return save.string() + ".minds"; }
void keep_minds_of(const fs::path& written, const fs::path& save) {
    const std::string minds = sim::keep_minds();
    std::error_code ec;
    if (minds.empty()) fs::remove(minds_file(save), ec);
    else if (!write_file_atomic(minds_file(save), mark_of(written) + minds)) log::warn(log::Cat::App, "{} was not written", minds_file(save).string());
}
void offer_minds_of(const char* guest_path) {
    const fs::path save = win32::host_path(guest_path, false);
    std::error_code ec;
    std::string text;
    if (constexpr uintmax_t kMost = 1 << 20; fs::file_size(minds_file(save), ec) < kMost && !ec) {
        std::ifstream in(minds_file(save), std::ios::binary);
        text.assign(std::istreambuf_iterator<char>(in), {});
        const std::string mark = mark_of(save);
        if (text.starts_with(mark)) text.erase(0, mark.size());
        else text.clear();
    }
    sim::offer_minds(std::move(text));
}

// int load(const char* path), 0x4a0b80: loads into the running game. A failure inside it leaves no game at all.
void load_in_game(Call& c) {
    std::string why;
    if (!loadable(ptr<char>(c.args[0]), why)) {
        ref<addr>(kLoadError) = message(why);
        c.r.eax = 0;
        return;
    }
    offer_minds_of(ptr<char>(c.args[0]));
    c.r.eax = call(g_load, {c.args[0]});
}
// void run_game(), 0x404af0: starts a game, or loads the file chosen in the main menu.
void run_game(Call&) {
    // After a load the same buffer holds a marker word instead of a path.
    if (std::string_view(ptr<char>(kMenuLoadFile)).ends_with(".piz")) {
        std::string why;
        if (!loadable(ptr<char>(kMenuLoadFile), why)) {
            static const addr format = guest::strdup("Invalid savegame!\n%s");
            call(0x526870, {ref<addr>(kMenu), format, message(why)});
            ref<char>(kMenuLoadFile) = 0;
            ref<uint32_t>(kMenuNext) = 0x15; // main menu
            return;
        }
        offer_minds_of(ptr<char>(kMenuLoadFile));
    }
    call(g_run_game);
}
void read_options(Call& c) {
    c.r.eax = call(g_read_options);
    constexpr int offered[] = {1, 2, 5, 10, 15, 20, 25, 30, 45, 60, 120}; // the options page shows no other values
    ref<int32_t>(0x57b9f0) = *std::ranges::min_element(offered, {}, [](int m) { return std::abs(m - g_autosave); });
}

// file: ".save_000.piz.tmp", which becomes save_000.piz.
bool commit_check(const std::string& name, const fs::path& file, std::string& why) {
    if (strncasecmp(name.c_str(), "save\\games\\", 11) != 0) return true;
    if (!check_save(file, why)) return false;
    keep_minds_of(file, file.parent_path() / file.stem().string().substr(1));
    return true;
}

// Views 1..7 are the city and the restaurant screens; higher ones are results and menus.
bool commands_accepted(addr game) {
    return game && ref<uint8_t>(game + 0x2d94) && ref<uint32_t>(game + kView) - 1 < 7 && !ref<uint32_t>(game + kNextView);
}
bool take(std::atomic<int64_t>& request) { // requests do not outlive a modal dialog
    const int64_t at = request.exchange(0);
    return at && now_ms() - at < 2000;
}
void quick_save(addr game) {
    static const addr title = guest::strdup("Quicksave");
    const bool ok = thiscall(0x487520, game, {title, kQuickSlot});
    log::info(log::Cat::App, "quick save {}", ok ? "written" : "failed");
}
void quick_load(addr game) {
    static const addr path = guest::strdup(kQuickFile);
    if (!call(0x4a0b80, {path})) { // hooked above
        thiscall(0x482b70, game, {0xfffe7976, to_guest(sim::texts()[223]), ref<addr>(kLoadError), 0});
        return;
    }
    thiscall(0x4850a0, game, {1, 0}); // the city, as after a load from the main menu; leaving the system view ends the pause
    log::info(log::Cat::App, "quick load done");
}
} // namespace

void main_menu_pass() { g_last_pass = 0; g_loading = false; }
void main_loop_pass() {
    const addr game = ref<addr>(kGame);
    if (!commands_accepted(game)) { g_last_pass = 0; return; }
    g_last_pass = now_ms();
    if (take(g_save_request)) quick_save(game);
    if (take(g_load_request)) {
        std::string why;
        if (!loadable(kQuickFile, why)) { log::warn(log::Cat::App, "no quick load: {}", why); return; }
        // Loading frees every object the restaurant views point to. The original only loads from the system view.
        g_loading = true;
        if (ref<uint32_t>(game + kView) != 7) { thiscall(0x4850a0, game, {7, 0}); return; }
    }
    if (g_loading && ref<uint32_t>(game + kView) == 7) { g_loading = false; quick_load(game); }
}
bool in_game() { return now_ms() - g_last_pass < 1000; }
void request_quick_save() { g_save_request = now_ms(); }
void request_quick_load() { g_load_request = now_ms(); }

void install_saves(const Settings& s) {
    win32::set_commit_check(commit_check);
    win32::remove_partial_saves();
    g_load = hook(0x4a0b80, "load game", load_in_game, 0);
    g_run_game = hook(0x404af0, "run game", run_game, 0);
    g_autosave = s.autosave_minutes;
    if (g_autosave > 0) g_read_options = hook(0x406a90, "read options", read_options, 0);
}
} // namespace pc2::game
