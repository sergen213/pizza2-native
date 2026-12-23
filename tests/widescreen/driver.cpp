// Runs the user's game without a window and obeys one command per line on stdin, answering each with one line. Used by
// live.py. Guest memory is read directly, so checks see the same window and gadget lists the game uses.
//   usage: widescreen_driver GAME_DIR EMPTY_SAVE_DIR WIDTH      (WIDTH 0 = 800 without the widescreen module)
#include "app/frame_store.h"
#include "app/keys.h"
#include "app/script.h"
#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "runtime/guest.h"
#include "win32/host.h"
#include <cstdio>
#include <iostream>
#include <sstream>
#include <thread>
#include <unistd.h>

using namespace pc2;
namespace {
struct Host : win32::Host {
    app::FrameStore frames;
    std::atomic<int> x{0}, y{0};
    void present(const win32::Frame& f) override { frames.store(f.pixels, f.width, f.height, f.pitch); }
    void set_cursor(uint32_t) override {}
    void warp_mouse(int nx, int ny) override { x = nx; y = ny; }
    int message_box(std::string_view t, std::string_view, uint32_t) override { log::warn(log::Cat::App, "message box: {}", t); return 1; }
} host;

bool start(const std::filesystem::path& game_dir, const std::filesystem::path& save_dir, int width, std::string& error) {
    win32::Options o;
    o.game_dir = game_dir; o.overlay_dir = save_dir; o.registry_file = save_dir / "registry.ini";
    o.screen_width = width ? width : 800;
    win32::install(o, host);
    const auto bink = resolve_nocase(game_dir, "binkw32.dll"), exe = resolve_nocase(game_dir, "fastfood2.exe");
    if (!bink || !exe) { error = "game files are missing"; return false; }
    if (!guest::load_module(*bink, true, error)) return false;
    const auto game = guest::load_module(*exe, false, error);
    if (!game) return false;
    if (width) game::install_widescreen(width);
    return guest::start_main(*game, 0x100000, error);
}
bool readable(uint32_t a, uint32_t words) { // a probe that cannot fault: the kernel copies
    int p[2];
    if (pipe(p)) return false;
    bool ok = true;
    for (uint32_t i = 0; ok && i < words; i += 1024) ok = ::write(p[1], guest::ptr(a + i * 4), std::min(words - i, 1024u) * 4) > 0 && [&] { char b[4096]; return ::read(p[0], b, sizeof b) > 0; }();
    close(p[0]); close(p[1]);
    return ok;
}
void nap(int ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
} // namespace

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    log::set_level(getenv("PC2_LOG") ? getenv("PC2_LOG") : "info");
    std::string error;
    if (!start(argv[1], argv[2], atoi(argv[3]), error)) { std::fprintf(stderr, "%s\n", error.c_str()); return 1; }
    for (std::string line; std::getline(std::cin, line);) {
        std::istringstream s(line);
        std::string op, a, reply = "ok";
        s >> op;
        int x = 0, y = 0;
        const auto button = [&] { std::string b; s >> b; return b == "right" ? win32::Button::Right : win32::Button::Left; };
        if (op == "move") { s >> x >> y; win32::post_mouse_move(x, y); }
        else if (op == "down" || op == "up") { s >> x >> y; win32::post_mouse_button(button(), op == "down", x, y); }
        else if (op == "click") {
            s >> x >> y; const auto b = button();
            win32::post_mouse_move(x, y); nap(60); win32::post_mouse_button(b, true, x, y); nap(80); win32::post_mouse_button(b, false, x, y);
        } else if (op == "key") {
            std::getline(s >> std::ws, a);
            if (const auto k = app::from_name(a)) { win32::post_key(k->vk, k->scan, k->extended, true, false); nap(60); win32::post_key(k->vk, k->scan, k->extended, false, false); }
            else reply = "unknown key";
        } else if (op == "text") { std::getline(s >> std::ws, a); for (char c : a) { win32::post_text({&c, 1}); nap(40); } }
        else if (op == "peek") {
            uint32_t at = 0, n = 1; s >> std::hex >> at >> std::dec >> n;
            if (!readable(at, n)) reply = "fault";
            else { reply.clear(); for (uint32_t i = 0; i < n; ++i) reply += std::format("{:x} ", guest::ref<uint32_t>(at + i * 4)); }
        } else if (op == "poke") { uint32_t at = 0, v = 0; s >> std::hex >> at >> v; if (readable(at, 1)) guest::ref<uint32_t>(at) = v; else reply = "fault"; }
        else if (op == "shot") {
            s >> a; app::Picture p;
            if (!host.frames.take(p) || !app::save_picture(p, a)) reply = "failed";
        } else if (op == "state") {
            const auto v = game::current_view();
            uint32_t code = 0; const bool gone = guest::has_exited(&code);
            reply = std::format("{} {} {} {} {} {} {} {} {}", int(gone), int(guest::crashed()), v.x, v.w, int(v.wide), host.frames.stored(), host.frames.changed(), int(host.x), int(host.y));
        } else if (op == "quit") { std::puts("ok"); break; }
        else reply = "unknown command";
        std::puts(reply.c_str());
        std::fflush(stdout);
    }
    std::fflush(stdout);
    win32::shutdown();
    _exit(guest::crashed() ? 1 : 0);
}
