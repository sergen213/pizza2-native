#include "app/script.h"
#include "app/keys.h"
#include "core/log.h"
#include "formats/png.h"
#include "runtime/guest.h"
#include "win32/host.h"
#include <atomic>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <thread>

namespace fs = std::filesystem;
using namespace std::chrono_literals;
namespace pc2::app {
namespace {
// Engine state the waits look at; the reference driver reads the same addresses.
constexpr guest::addr kCurrentScreen = 0x57c5b8, kScreenState = 0x56386c, kFilm = 0x57df90, kGameLoop = 0x57c670;
constexpr uint32_t kGameRunning = 0x2d94, kWorldClock = 0x94;
uint32_t word(guest::addr a) { return guest::ref<volatile uint32_t>(a); }
bool game_running() { const uint32_t g = word(kGameLoop); return g && guest::ref<volatile uint8_t>(g + kGameRunning); }
std::string game_clock() {
    if (!game_running()) return "none";
    const guest::addr c = word(word(kGameLoop) + kWorldClock);
    return std::format("year {} season {} quarter {} step {} period {}", guest::ref<uint16_t>(c + 4), guest::ref<uint8_t>(c + 0x18), guest::ref<uint8_t>(c + 0x19), word(c + 0x10), word(c + 0x14));
}
std::atomic<uint64_t> g_pointer{0};
} // namespace

void script_pointer_warped(int x, int y) { g_pointer = uint64_t(uint32_t(x)) << 32 | uint32_t(y); }
bool save_picture(const Picture& p, const fs::path& file) {
    formats::Image image;
    image.width = p.width; image.height = p.height;
    image.rgba.resize(p.pixels.size());
    for (size_t i = 0; i < p.pixels.size(); ++i) {
        const uint32_t v = p.pixels[i], r = v >> 11, g = v >> 5 & 63, b = v & 31;
        image.rgba[i] = (r << 3 | r >> 2) | (g << 2 | g >> 4) << 8 | (b << 3 | b >> 2) << 16 | 0xff000000u;
    }
    std::string error;
    return formats::write_png(file, image, error);
}

ScriptResult run_script(const fs::path& file, const fs::path& out, FrameStore& frames, const ScriptWindow& window) {
    std::ifstream in(file);
    if (!in) return {false, "cannot read " + file.string()};
    fs::create_directories(out);
    std::string line;
    int number = 0;
    const auto sleep = [](int ms) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(ms);
        while (std::chrono::steady_clock::now() < end && !guest::has_exited()) std::this_thread::sleep_for(std::min<std::chrono::nanoseconds>(10ms, end - std::chrono::steady_clock::now()));
    };
    const auto click = [&](int x, int y, win32::Button b) {
        win32::post_mouse_move(x, y); sleep(60);
        win32::post_mouse_button(b, true, x, y); sleep(80);
        win32::post_mouse_button(b, false, x, y); sleep(60);
    };
    while (std::getline(in, line)) {
        ++number;
        if (guest::has_exited()) return {false, std::format("line {}: the game has exited", number)};
        std::istringstream s(line);
        std::string op, a;
        if (!(s >> op) || op[0] == '#') continue;
        int x = 0, y = 0;
        const auto button = [&] { std::string b; s >> b; return b == "right" ? win32::Button::Right : win32::Button::Left; };
        if (op == "wait") { s >> x; sleep(x); }
        else if (op == "move") { s >> x >> y; win32::post_mouse_move(x, y); sleep(30); }
        else if (op == "down" || op == "up") { s >> x >> y; win32::post_mouse_button(button(), op == "down", x, y); sleep(30); }
        else if (op == "click") { s >> x >> y; click(x, y, button()); }
        else if (op == "dblclick") { s >> x >> y; const auto b = button(); click(x, y, b); click(x, y, b); }
        else if (op == "drag") {
            int x1, y1, ms;
            s >> x >> y >> x1 >> y1 >> ms;
            const auto b = button();
            win32::post_mouse_move(x, y); sleep(60);
            win32::post_mouse_button(b, true, x, y); sleep(60);
            // Relative motion from wherever the game last put the pointer: map scrolling recentres it on every move.
            script_pointer_warped(x, y);
            const auto at = [] { const uint64_t v = g_pointer; return std::pair(int(int32_t(v >> 32)), int(int32_t(v))); };
            for (int i = 1, n = std::max(ms / 16, 1), px = 0, py = 0; i <= n; ++i) {
                const int tx = (x1 - x) * i / n, ty = (y1 - y) * i / n;
                auto [cx, cy] = at();
                cx += tx - px; cy += ty - py; px = tx; py = ty;
                script_pointer_warped(cx, cy);
                win32::post_mouse_move(cx, cy);
                sleep(16);
            }
            sleep(60);
            const auto [ex, ey] = at();
            win32::post_mouse_button(b, false, ex, ey); sleep(60);
        } else if (op == "key") {
            std::getline(s >> std::ws, a);
            const auto k = from_name(a);
            if (!k) return {false, std::format("line {}: unknown key {}", number, a)};
            win32::post_key(k->vk, k->scan, k->extended, true, false); sleep(60);
            win32::post_key(k->vk, k->scan, k->extended, false, false); sleep(60);
        } else if (op == "hold") {
            s >> a >> x;
            const auto k = from_name(a);
            if (!k) return {false, std::format("line {}: unknown key {}", number, a)};
            win32::post_key(k->vk, k->scan, k->extended, true, false);
            if (a.size() == 1) win32::post_text(a);
            sleep(x);
            win32::post_key(k->vk, k->scan, k->extended, false, false);
        } else if (op == "text") { std::getline(s >> std::ws, a); for (char c : a) { win32::post_text({&c, 1}); sleep(40); } }
        else if (op == "change") { s >> x; if (!frames.wait_change(frames.changed(), std::chrono::milliseconds(x))) return {false, std::format("line {}: the picture did not change", number)}; }
        else if (op == "stable") {
            s >> x >> y;
            const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(y);
            for (uint64_t seen = frames.changed(); std::chrono::steady_clock::now() < end; seen = frames.changed())
                if (!frames.wait_change(seen, std::chrono::milliseconds(x))) break;
        } else if (op == "shot") {
            s >> a;
            Picture p;
            if (!frames.take(p)) return {false, std::format("line {}: no picture yet", number)};
            if (!save_picture(p, out / a)) return {false, "cannot write " + (out / a).string()};
        } else if (op == "window") { s >> a; if (window.save && !window.save(out / a)) return {false, "cannot save the window picture"}; }
        else if (op == "point") { s >> x >> y; if (window.point) window.point(x, y); sleep(30); }
        else if (op == "pace" || op == "pace_moving") {
            s >> x;
            std::getline(s >> std::ws, a);
            if (window.measure) log::info(log::Cat::Renderer, "pace, {}: {}", a, window.measure(std::chrono::milliseconds(x), op == "pace_moving"));
        }
        else if (op == "mark") { std::getline(s >> std::ws, a); log::info(log::Cat::App, "script: {} (presents {}, changed {})", a, frames.stored(), frames.changed()); }
        else if (op == "clock") log::info(log::Cat::App, "script: clock {}", game_clock());
        else if (op == "wait_films" || op == "wait_screen" || op == "wait_game") {
            uint32_t screen = 0;
            if (op == "wait_screen") s >> std::setbase(0) >> screen;
            const auto end = std::chrono::steady_clock::now() + 180s;
            const auto done = [&] {
                if (op == "wait_films") return word(kCurrentScreen) != 0;
                if (op == "wait_screen") return word(kCurrentScreen) == screen && word(kScreenState) == 0;
                return game_running();
            };
            while (!done()) {
                if (guest::has_exited() || std::chrono::steady_clock::now() > end) return {false, std::format("line {}: {} did not finish", number, op)};
                if (op == "wait_films" && word(kFilm)) { win32::post_key(27, 1, false, true, false); sleep(60); win32::post_key(27, 1, false, false, false); }
                sleep(op == "wait_films" ? 140 : 20);
            }
        }
        else if (op == "wait_clock") { // season 0..3, quarter of an hour 0..95, timeout in seconds
            int season = 0, quarter = 0, timeout = 240;
            s >> season >> quarter >> timeout;
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(timeout);
            for (;;) {
                if (game_running()) {
                    const guest::addr c = word(word(kGameLoop) + kWorldClock);
                    if (std::pair(int(guest::ref<uint8_t>(c + 0x18)), int(guest::ref<uint8_t>(c + 0x19))) >= std::pair(season, quarter)) break;
                }
                if (guest::has_exited() || std::chrono::steady_clock::now() > end) return {false, std::format("line {}: the clock was not reached", number)};
                sleep(20);
            }
        } else if (op == "copy") { // a file the game wrote, by its Windows path
            std::string to;
            s >> a >> to;
            const fs::path from = win32::host_path(a, false);
            std::error_code ec;
            if (from.empty() || !fs::copy_file(from, out / to, fs::copy_options::overwrite_existing, ec)) return {false, std::format("line {}: {} does not exist", number, a)};
        } else if (op == "wait_exit") {
            s >> x;
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(x ? x : 20);
            while (!guest::has_exited()) if (std::chrono::steady_clock::now() > end) return {false, std::format("line {}: the game did not exit", number)}; else sleep(20);
            return {true, {}};
        } else if (op == "chord") { // Ctrl+S and the like
            std::string mod;
            s >> mod >> a;
            const auto m = from_name(mod), k = from_name(a);
            if (!m || !k) return {false, std::format("line {}: unknown keys {} {}", number, mod, a)};
            win32::post_key(m->vk, m->scan, m->extended, true, false); sleep(40);
            win32::post_key(k->vk, k->scan, k->extended, true, false);
            if (m->vk == 0x11 && k->vk >= 'A' && k->vk <= 'Z') win32::post_control_char(k->vk - 'A' + 1);
            sleep(60);
            win32::post_key(k->vk, k->scan, k->extended, false, false); sleep(40);
            win32::post_key(m->vk, m->scan, m->extended, false, false); sleep(60);
        }
        else if (op == "quit") { win32::post_close(); return {true, {}}; }
        else return {false, std::format("line {}: unknown command {}", number, op)};
    }
    return {true, {}};
}
} // namespace pc2::app
