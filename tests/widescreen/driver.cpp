// Runs the user's game without a window and obeys one command per line on stdin, answering each with one line. Used by
// live.py. Guest memory is read directly, so checks see the same window and gadget lists the game uses.
//   usage: widescreen_driver GAME_DIR EMPTY_SAVE_DIR WIDTH      (WIDTH 0 = 800 without the widescreen module; PC2_ORIGINAL=1: without native code;
//   PC2_WITHOUT_PROGRAM=1: without fastfood2.exe)
#include "app/frame_store.h"
#include "app/keys.h"
#include "app/script.h"
#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "installer/installer.h"
#include "port/films.h"
#include "port/port.h"
#include "port/program_content.h"
#include "port/without_program.h"
#include "runtime/guest.h"
#include "runtime/heap_check.h"
#include "win32/host.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <iostream>
#include <optional>
#include <sstream>
#include <sys/syscall.h>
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

// "call" requests run on the game's main thread between two frames (0x526100, called once per tick without a lock).
struct Request { uint32_t function, self; std::vector<uint32_t> args; uint32_t result = 0; };
std::atomic<Request*> request{nullptr};
guest::addr draw_game = 0;
void on_draw_game(guest::Call& c) {
    if (Request* r = request.load()) {
        std::vector<uint32_t>& a = r->args;
        a.resize(6);
        switch (a.back()) { // number of arguments, stored behind them
        case 0: r->result = guest::thiscall(r->function, r->self); break;
        case 1: r->result = guest::thiscall(r->function, r->self, {a[0]}); break;
        case 2: r->result = guest::thiscall(r->function, r->self, {a[0], a[1]}); break;
        default: r->result = guest::thiscall(r->function, r->self, {a[0], a[1], a[2]}); break;
        }
        request = nullptr;
    }
    guest::thiscall(draw_game, c.r.ecx);
}

bool start(const std::filesystem::path& game_dir, const std::filesystem::path& save_dir, int width, std::string& error) {
    win32::Options o;
    o.game_dir = game_dir; o.overlay_dir = save_dir; o.registry_file = save_dir / "registry.ini";
    o.screen_width = width ? width : 800;
    win32::install(o, host);
    const auto exe = resolve_nocase(game_dir, "fastfood2.exe");
    if (!exe) { error = "game files are missing"; return false; }
    port::provide_films();
    const bool without_program = getenv("PC2_WITHOUT_PROGRAM");
    std::optional<guest::Module> game;
    if (without_program ? !port::begin_without_program(error) : !(game = guest::load_module(*exe, false, error))) return false;
    Paths paths;
    paths.data = save_dir;
    auto content = installer::program_content(paths, game_dir);
    if (!content) { error = "the content of the program is missing"; return false; }
    port::set_program_content(std::move(content->texts), content->archive, content->furniture);
    port::install_host();
    if (!getenv("PC2_ORIGINAL")) port::install();
    Settings settings;
    game::install_timing(settings);
    game::install_saves(settings);
    // Stands in for the art of the fixed pages: green left of their content, red right of it.
    const auto scene = [](const std::string&) {
        std::vector<game::SceneArt> art;
        for (const auto [x, w, colour] : {std::array{-728, 728, 0x07e0}, std::array{0, 596, 0x8410}, std::array{596, 728, 0xf800}})
            art.push_back({x, 0, w, 551, std::vector<uint16_t>(size_t(w) * 551, uint16_t(colour))});
        return art;
    };
    if (width) game::install_widescreen(width, getenv("PC2_NO_PAGES") ? game::SceneLoader{} : scene);
    draw_game = guest::hook(0x526100, "test requests", on_draw_game, 0, 7);
    return game ? guest::start_main(*game, 0x100000, error) : port::start_without_program(0x100000, error);
}
// Looks at the game while it runs, so an object can go away in the meantime: that is no error of the game.
bool readable(uint32_t a, uint32_t words) { // a probe that cannot fault: the kernel copies
    int p[2];
    if (pipe(p)) return false;
    bool ok = true;
    for (uint32_t i = 0; ok && i < words; i += 1024) ok = syscall(SYS_write, p[1], guest::ptr(a + i * 4), size_t(std::min(words - i, 1024u) * 4)) > 0 && [&] { char b[4096]; return ::read(p[0], b, sizeof b) > 0; }();
    close(p[0]); close(p[1]);
    return ok;
}
struct __attribute__((packed)) Word { uint32_t value; };                // at any address
PC2_UNCHECKED uint32_t look(uint32_t a) { return guest::ptr<const volatile Word>(a)->value; }
PC2_UNCHECKED void change(uint32_t a, uint32_t v) { guest::ptr<volatile Word>(a)->value = v; }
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
            else { reply.clear(); for (uint32_t i = 0; i < n; ++i) reply += std::format("{:x} ", look(at + i * 4)); }
        } else if (op == "poke") { uint32_t at = 0, v = 0; s >> std::hex >> at >> v; if (readable(at, 1)) change(at, v); else reply = "fault"; }
        else if (op == "fill" || op == "count") { // address, bytes, value: marks a buffer, counts what is still marked
            uint32_t at = 0, n = 0, v = 0; s >> std::hex >> at >> std::dec >> n >> std::hex >> v;
            if (!readable(at, n / 4)) reply = "fault";
            else if (op == "fill") std::memset(guest::ptr(at), int(v), n);
            else reply = std::to_string(std::count(guest::ptr<uint8_t>(at), guest::ptr<uint8_t>(at) + n, uint8_t(v)));
        } else if (op == "marked") { // address, width, height, stride, value: rows and columns of 3-byte pixels still marked
            uint32_t at = 0, w = 0, h = 0, stride = 0, v = 0; s >> std::hex >> at >> std::dec >> w >> h >> stride >> std::hex >> v;
            uint32_t n = 0, l = w, r = 0, t = h, b = 0;
            if (!readable(at, h * stride / 4)) reply = "fault";
            else {
                for (uint32_t y = 0; y < h; ++y)
                    for (uint32_t x = 0; x < w; ++x)
                        if (const uint8_t* p = guest::ptr<uint8_t>(at + y * stride + x * 3); p[0] == v && p[1] == v && p[2] == v) { ++n; l = std::min(l, x); r = std::max(r, x + 1); t = std::min(t, y); b = std::max(b, y + 1); }
                reply = std::format("{} {} {} {} {}", n, l, t, r, b);
            }
        }
        else if (op == "call") { // function, this, up to 3 arguments
            Request r;
            s >> std::hex >> r.function >> r.self;
            for (uint32_t v; s >> v;) r.args.push_back(v);
            const uint32_t n = uint32_t(r.args.size());
            r.args.resize(6); r.args[5] = n;
            request = &r;
            while (request.load() && !guest::has_exited()) nap(1);
            reply = std::format("{:x}", r.result);
        } else if (op == "quicksave") game::request_quick_save();
        else if (op == "quickload") game::request_quick_load();
        else if (op == "speed") { double v = 1; s >> v; game::set_speed(v); }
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
