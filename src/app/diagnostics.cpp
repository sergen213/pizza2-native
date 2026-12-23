#include "app/diagnostics.h"
#include "app/session.h"
#include "audio/mixer.h"
#include "core/log.h"
#include "formats/archive.h"
#include "installer/installer.h"
#include "runtime/guest.h"
#include "runtime/sync.h"
#include "version.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <numeric>
#include <sys/resource.h>
#include <sys/utsname.h>
#include <unistd.h>

namespace fs = std::filesystem;
namespace pc2::app {
namespace {
std::string first_line(const char* file, std::string_view key) {
    std::ifstream in(file);
    for (std::string l; std::getline(in, l);)
        if (l.starts_with(key)) { 
            const auto c = l.find_first_of(":=");
            const auto from = c == l.npos ? c : l.find_first_not_of(" \t\"", c + 1);
            return from == l.npos ? l : l.substr(from, l.find_last_not_of(" \t\"") - from + 1);
        }
    return "unknown";
}
void check(std::vector<TestResult>& out, std::string name, const std::function<std::pair<std::string, std::string>()>& f) {
    const auto t = std::chrono::steady_clock::now();
    auto [status, reason] = f();
    out.push_back({std::move(name), std::move(status), std::move(reason), std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count()});
}
std::pair<std::string, std::string> renderer_check(Backend b) {
    if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return {"BLOCKED", std::string("no display: ") + SDL_GetError()};
    WindowRequest r;
    r.title = "pizza2-native self-test"; r.w = 320; r.h = 240; r.hidden = true;
    auto wc = create_window_and_canvas(r, b);
    std::pair<std::string, std::string> result{"FAIL", wc.error};
    if (wc.canvas) {
        // Upload, composite and read back a known picture.
        const LayerId l = wc.canvas->create_layer(4, 4, 2);
        std::vector<uint16_t> px(16, 0xf800);
        wc.canvas->upload_layer(l, {0, 0, 4, 4}, px.data(), 8, PixelFormat::RGB565, false);
        SpriteDraw d;
        d.dest = {2, 0, 2, 4}; d.color = 0xff00ff00;
        wc.canvas->draw(l, {&d, 1});
        int w = 0, h = 0;
        const auto got = wc.canvas->read_layer(l, w, h);
        const bool ok = w == 8 && h == 8 && got[0] == 0xff0000ffu && got[7] == 0xff00ff00u;
        result = ok ? std::pair<std::string, std::string>{"PASS", wc.canvas->stats().device} : std::pair<std::string, std::string>{"FAIL", "the picture read back is wrong"};
        wc.canvas->destroy_layer(l);
        wc.canvas.reset();
    }
    if (wc.window) SDL_DestroyWindow(wc.window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    return result;
}
} // namespace

int self_test(const Settings& s, const Paths& paths, const fs::path& json) {
    std::vector<TestResult> t;
    installer::Validation v;
    const bool have_game = !s.game_dir.empty() && fs::exists(s.game_dir);
    check(t, "installation_detection", [&]() -> std::pair<std::string, std::string> {
        if (!have_game) return {"BLOCKED", "no game directory is configured"};
        return {"PASS", ""};
    });
    check(t, "installation_integrity", [&]() -> std::pair<std::string, std::string> {
        if (!have_game) return {"BLOCKED", "no game directory is configured"};
        v = installer::validate(s.game_dir, true);
        const auto bad = std::ranges::find_if(v.issues, &installer::ValidationIssue::required);
        if (bad != v.issues.end()) return {"FAIL", bad->file + ": " + bad->detail};
        if (!v.issues.empty()) return {"PASS", std::format("playable, but {} other files differ, first {}: {}", v.issues.size(), v.issues.front().file, v.issues.front().detail)};
        if (!v.ok) return {"FAIL", "invalid"};
        return {v.version.supported ? "PASS" : "FAIL", v.version.label};
    });
    check(t, "resource_archives", [&]() -> std::pair<std::string, std::string> {
        if (!have_game) return {"BLOCKED", "no game directory is configured"};
        size_t entries = 0;
        for (const char* n : {"main.pak", "iso.pak", "movie.pak", "sound.pak", "update.pak"}) {
            const auto p = resolve_nocase(s.game_dir, std::string("Resources\\") + n);
            std::string e;
            const auto a = p ? formats::Archive::open(*p, e) : std::nullopt;
            if (!a) return {"FAIL", std::string(n) + ": " + (p ? e : "missing")};
            entries += a->entries().size();
        }
        return {"PASS", std::to_string(entries) + " entries"};
    });
    check(t, "guest_execution", []() -> std::pair<std::string, std::string> {
        if (!guest::init_memory()) return {"FAIL", "the low 4 GiB of the address space are not available"};
        // mov eax,[esp+4]; imul eax,eax,3; ret 4
        const guest::addr code = guest::alloc_pages(16, true);
        constexpr uint8_t body[] = {0x8b, 0x44, 0x24, 4, 0x6b, 0xc0, 3, 0xc2, 4, 0};
        std::copy(std::begin(body), std::end(body), guest::ptr<uint8_t>(code));
        const uint32_t h = guest::create_thread(code, 14, 0, false, nullptr);
        const uint32_t hs[] = {h};
        if (!h || guest::wait_objects(hs, false, 3000) != 0) return {"FAIL", "32-bit code does not run; modify_ldt may be blocked"};
        const auto r = guest::handles().as<guest::ThreadObject>(h)->exit_code();
        return {r == 42 ? "PASS" : "FAIL", ""};
    });
    check(t, "renderer_vulkan", [] { return renderer_check(Backend::Vulkan); });
    check(t, "renderer_opengl", [] { return renderer_check(Backend::OpenGL); });
    check(t, "audio_output", [&]() -> std::pair<std::string, std::string> {
        audio::Mixer m;
        std::string e;
        if (!m.open(s.audio_device, e)) return {"BLOCKED", e};
        for (int i = 0; i < 100 && !m.mixed_frames(); ++i) SDL_Delay(10);
        return {m.mixed_frames() > 0 ? "PASS" : "FAIL", m.mixed_frames() ? "" : "the device does not request samples"};
    });
    check(t, "save_directory", [&]() -> std::pair<std::string, std::string> {
        const fs::path dir = s.save_dir.empty() ? paths.saves() : s.save_dir;
        std::error_code ec;
        fs::create_directories(dir, ec);
        const fs::path probe = dir / ".write-test";
        { std::ofstream(probe) << "ok"; }
        const bool ok = fs::file_size(probe, ec) == 2;
        fs::remove(probe, ec);
        return {ok ? "PASS" : "FAIL", ok ? "" : "not writable"};
    });
    check(t, "gameplay", []() -> std::pair<std::string, std::string> { return {"UNVERIFIED", "not covered by the self-test; see TEST_RESULTS.md"}; });

    int code = 0;
    for (const auto& r : t) {
        std::cout << std::format("{:11} {:24} {:8.1f} ms  {}\n", r.status, r.name, r.ms, r.reason);
        if (r.status == "FAIL") code = 1;
        else if (r.status == "BLOCKED" && !code) code = 2;
    }
    if (!json.empty()) {
        nlohmann::ordered_json j;
        j["project"] = "pizza2-native"; j["version"] = PC2_VERSION; j["platform"] = "linux-x86_64";
        j["installation"] = {{"detected", have_game}, {"source", v.version.source}, {"version", v.version.id}, {"validated", v.ok}};
        std::string backend = "none";
        for (const auto& r : t) if (r.name.starts_with("renderer_") && r.status == "PASS") { backend = r.name.substr(9); break; }
        j["renderer"] = {{"backend", backend}, {"initialized", backend != "none"}};
        for (const auto& r : t) {
            nlohmann::ordered_json e{{"name", r.name}, {"status", r.status}, {"duration_ms", std::round(r.ms * 10) / 10}};
            if (!r.reason.empty()) e["reason"] = r.reason;
            j["tests"].push_back(e);
        }
        std::ofstream out(json);
        out << j.dump(2) << '\n';
        if (!out) { std::cerr << "cannot write " << json.string() << '\n'; return 1; }
    }
    return code;
}

std::string report(const Settings& s, const Paths& paths) {
    utsname u{};
    uname(&u);
    std::string r = std::format("pizza2-native {}\n\nSystem\n  kernel   {} {}\n  distro   {}\n  cpu      {}\n  threads  {}\n  memory   {}\n  session  {} / {}\n", PC2_VERSION, u.release, u.machine,
        first_line("/etc/os-release", "PRETTY_NAME"), first_line("/proc/cpuinfo", "model name"), sysconf(_SC_NPROCESSORS_ONLN), first_line("/proc/meminfo", "MemTotal"),
        std::getenv("XDG_SESSION_TYPE") ? std::getenv("XDG_SESSION_TYPE") : "?", std::getenv("XDG_CURRENT_DESKTOP") ? std::getenv("XDG_CURRENT_DESKTOP") : "?");
    if (SDL_InitSubSystem(SDL_INIT_VIDEO)) {
        r += std::format("  video    {}\n", SDL_GetCurrentVideoDriver());
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        for (int i = 0; i < n; ++i)
            if (const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(ids[i])) r += std::format("  display  {}x{} @ {:.2f} Hz, scale {:.2f}\n", int(m->w * m->pixel_density), int(m->h * m->pixel_density), m->refresh_rate, SDL_GetDisplayContentScale(ids[i]));
        SDL_free(ids);
        SDL_QuitSubSystem(SDL_INIT_VIDEO);
    }
    r += "\nInstallation\n";
    if (s.game_dir.empty()) r += "  none configured\n";
    else {
        const auto v = installer::validate(s.game_dir, false);
        r += std::format("  version  {} ({})\n  supported {}  files {}  problems {}\n", v.version.label, v.version.id, v.version.supported, v.checked_files, v.issues.size());
        for (const auto& i : v.issues) r += "    " + i.file + ": " + i.detail + "\n";
    }
    r += "\nSettings\n";
    IniFile ini;
    ini.load(paths.config_file());
    constexpr const char* keys[] = {"display.renderer", "display.window_mode", "display.width", "display.height", "display.aspect", "display.filter", "display.art", "display.vsync", "display.fps_limit", "audio.master", "input.edge_scroll", "input.controller", "gameplay.speed_keys", "gameplay.autosave_minutes"};
    for (const char* k : keys) r += std::format("  {} = {}\n", k, ini.get(k, "(default)"));
    r += "\nLast log\n";
    std::ifstream log(paths.log_file());
    std::vector<std::string> lines;
    for (std::string l; std::getline(log, l);) lines.push_back(l);
    for (size_t i = lines.size() > 200 ? lines.size() - 200 : 0; i < lines.size(); ++i) r += "  " + lines[i] + "\n";
    // Names of people and mount points do not belong in a report.
    const auto hide = [&](std::string what, std::string_view with) { if (what.size() > 1) for (size_t p = 0; (p = r.find(what, p)) != r.npos; p += with.size()) r.replace(p, what.size(), with); };
    hide(s.game_dir.string(), "<game>");
    hide(s.save_dir.string(), "<saves>");
    hide(paths.data.string(), "<data>");
    if (const char* home = std::getenv("HOME")) hide(home, "~");
    if (const char* user = std::getenv("USER"); user && std::string_view(user).size() > 2) hide(user, "<user>");
    return r;
}

int print_benchmark(const FrameStats& f, const std::string& renderer, int w, int h, uint64_t game_presents) {
    auto v = f.intervals;
    if (v.size() < 10 || f.seconds <= 0) { std::cout << "not enough frames were presented\n"; return 1; }
    std::ranges::sort(v);
    const auto at = [&](double q) { return v[std::min(v.size() - 1, size_t(q * double(v.size())))]; };
    const auto low = [&](double share) { // mean of the slowest share, as FPS
        const size_t n = std::max<size_t>(1, size_t(share * double(v.size())));
        return 1000.0 * double(n) / std::accumulate(v.end() - long(n), v.end(), 0.0);
    };
    rusage u{};
    getrusage(RUSAGE_SELF, &u);
    const double cpu = double(u.ru_utime.tv_sec + u.ru_stime.tv_sec) + double(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
    std::cout << std::format("renderer             {}\nwindow               {}x{}\npresented            {} frames in {:.1f} s\naverage              {:.1f} FPS\n1% low               {:.1f} FPS\n0.1% low             {:.1f} FPS\n"
                             "frame time median    {:.3f} ms\nframe time 95%       {:.3f} ms\nframe time 99%       {:.3f} ms\ngame pictures        {:.1f}/s ({:.1f}/s with new content)\ncpu time             {:.1f} s total process\npeak memory          {} MiB\n",
        renderer, w, h, f.presents, f.seconds, double(f.presents) / f.seconds, low(0.01), low(0.001), at(0.5), at(0.95), at(0.99), double(game_presents) / f.seconds, double(f.content) / f.seconds, cpu, u.ru_maxrss / 1024);
    std::cout << "Presented frames without new content repeat the last picture; the game itself draws at the rate shown under 'game pictures'.\n";
    return 0;
}
} // namespace pc2::app
