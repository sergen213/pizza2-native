#include "installed.h"
#include "sound_recorder.h"
#include <algorithm>
#include <cmath>
#include <numeric>
#include "audio/mixer.h"
#include "port/films.h"
#include "port/sound.h"
#include "sim/film_screen.h"
#include "sim/film_playback.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/window_ports.h"
#include "video/film.h"
#include "win32/internal.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::Call, guest::ptr, guest::ref, guest::thiscall, guest::call, guest::to_guest;
constexpr addr kSoundObject = 0x57ba0c;
constexpr uint32_t kFileHandle = 0x800000, kWhole = 0x80000, kDoubled = 0x40000000;

// Every function of the film library, of one side.
struct Library {
    addr open, close, decode, copy, next, wait, go_to, sound_system, direct_sound;
    template <class Find> explicit Library(Find find)
        : open(find("_BinkOpen@8")), close(find("_BinkClose@4")), decode(find("_BinkDoFrame@4")), copy(find("_BinkCopyToBuffer@28")), next(find("_BinkNextFrame@4")),
          wait(find("_BinkWait@4")), go_to(find("_BinkGoto@12")), sound_system(find("_BinkSetSoundSystem@8")), direct_sound(find("_BinkOpenDirectSound@4")) {}
};
class FilmCompare : public Compare {
protected:
    static constexpr uint32_t kPictureBytes = 800 * 600 * 2;
    addr name = 0, pictures[2] = {};
    void SetUp() override {
        Compare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        name = guest::alloc(260);
        for (addr& p : pictures) p = guest::alloc(kPictureBytes);
    }
    static Library native() { return Library([](const char* n) { return guest::find_export("binkw32", n); }); }
    // The original library, for the comparison only. Its start function runs on the calling thread.
    static std::optional<Library> original() {
        std::string error;
        const auto path = resolve_nocase(std::getenv("PC2_GAME_DIR"), "binkw32.dll");
        if (!path) return {};
        static const auto module = guest::load_module(*path, true, error);
        if (!module) return {};
        call(module->entry, {module->base, 1, 0});
        return Library([](const char* n) { return guest::module_export(*module, n); });
    }
    addr open(const Library& l, const char* film) {
        std::strcpy(ptr<char>(name), film);
        const uint32_t file = thiscall(0x4025e0, ref<addr>(ref<addr>(0x57c5e0) + 0x10), {name});
        return call(l.open, {file, kFileHandle});
    }
    // The original only writes what has changed since the last frame, so each side keeps its picture.
    void show(const Library& l, addr film, addr picture, uint32_t format, bool doubled) {
        call(l.copy, {film, picture, ref<uint32_t>(film) * (doubled ? 4 : 2), ref<uint32_t>(film + 4), 0, 0, kWhole | format | (doubled ? kDoubled : 0)});
    }
};
const char* const kFilms[] = {"s2000_s.bik", "intro_nix_s.bik", "intro_feuer_s.bik", "lost_s.bik", "won_s.bik", "credits_s.bik", "arbeitslos.bik", "kakerlake.bik", "koch_w.bik", "stat_bank.bik", "stat_oper.bik"};
} // namespace

TEST(FilmAudio, FirstBlockAndRestartRespectVolume) {
    for (int channels : {1, 2}) {
        audio::Mixer mixer;
        video::FilmSound sound(mixer, audio::Mixer::kRate, channels);
        float block[16];
        const auto play = [&] {
            sound.start(0);
            sound.add(std::vector<int16_t>(size_t(channels) * 16, 16384), 1);
            mixer.mix(block, 8);
        };
        mixer.set_volumes(50, 50, 50);
        play();
        for (float sample : block) EXPECT_EQ(sample, 0.125f);
        mixer.set_volumes(100, channels == 2 ? 0 : 100, channels == 1 ? 0 : 100);
        play();
        for (float sample : block) EXPECT_EQ(sample, 0);
    }
}

// The same frames, pixel by pixel. Two decoders may round differently; how often is printed.
TEST_F(FilmCompare, Pictures) {
    on_guest([&] {
        const auto theirs = original();
        if (!theirs) GTEST_SKIP() << "binkw32.dll is missing";
        const Library ours = native();
        size_t pixels = 0, different = 0, frames = 0;
        int most = 0;
        for (size_t f = 0; f < std::size(kFilms); ++f) {
            const char* const film = kFilms[f];
            const uint32_t format = f % 3 == 1 ? 9 : 10;        // 555 or 565
            const bool doubled = f % 2;
            const addr a = open(*theirs, film), b = open(ours, film);
            ASSERT_TRUE(a && b) << film;
            for (uint32_t i = 0; i < 16; i += 4) EXPECT_EQ(ref<uint32_t>(a + i), ref<uint32_t>(b + i)) << film << " " << i;
            for (const addr p : pictures) std::memset(ptr(p), 0, kPictureBytes);
            const uint32_t size = ref<uint32_t>(a) * ref<uint32_t>(a + 4) * (doubled ? 4 : 1), last = ref<uint32_t>(a + 8), n = std::min(last, 500u);
            for (uint32_t i = 1; i <= n; ++i) {
                call(theirs->decode, {a}); call(ours.decode, {b});
                show(*theirs, a, pictures[0], format, doubled); show(ours, b, pictures[1], format, doubled);
                const uint16_t *const x = ptr<uint16_t>(pictures[0]), *const y = ptr<uint16_t>(pictures[1]);
                const int green = format == 10 ? 6 : 5;
                for (uint32_t k = 0; k < size; ++k) {
                    if (x[k] == y[k]) continue;
                    ++different;
                    const auto part = [&](uint16_t v, int c) { return c == 0 ? v & 31 : c == 1 ? v >> 5 & ((1 << green) - 1) : v >> (5 + green); };
                    for (int c = 0; c < 3; ++c) most = std::max(most, std::abs(part(x[k], c) - part(y[k], c)));
                }
                pixels += size;
                ++frames;
                if (i < last) { call(theirs->next, {a}); call(ours.next, {b}); }
                EXPECT_EQ(ref<uint32_t>(a + 12), ref<uint32_t>(b + 12)) << film;
            }
            call(theirs->close, {a}); call(ours.close, {b});
        }
        std::cout << frames << " frames, " << pixels << " pixels, " << different << " differ, the most by " << most << " steps\n";
        EXPECT_LT(double(different), double(pixels) * 1e-4);
        EXPECT_LE(most, 1);
    });
}

namespace {
// Plays a film for a while as the game does, with a pause of the program in between. Both sides share the sound mixer, which this
// function runs itself in time.
struct Played { std::vector<uint32_t> number, ms; std::vector<float> sound; uint32_t overslept = 0; };  // ms: longer than it wanted to sleep
Played play(const Library& l, addr film, uint32_t length_ms, uint32_t pause_after) {
    Played p;
    audio::Mixer& mixer = win32::mixer();
    call(l.decode, {film});
    call(l.next, {film});
    call(l.go_to, {film, 1, 0});
    const uint32_t begin = win32::now_ms();
    size_t mixed = 0;
    const auto nap = [&](uint32_t us) {
        const uint32_t before = win32::now_ms();
        usleep(us);
        p.overslept = std::max(p.overslept, win32::now_ms() - before);
    };
    const auto mix_until = [&](uint32_t t) {
        p.sound.resize(size_t(t) * 96);
        for (; mixed < size_t(t) * 48; mixed += 48) mixer.mix(p.sound.data() + mixed * 2, 48);
    };
    for (uint32_t t = 0; t < length_ms; t = win32::now_ms() - begin) {
        mix_until(t);
        if (!call(l.wait, {film})) {
            const uint32_t number = ref<uint32_t>(film + 12);
            call(l.decode, {film});
            p.number.push_back(number);
            p.ms.push_back(win32::now_ms() - begin);
            if (number == ref<uint32_t>(film + 8)) call(l.go_to, {film, 1, 0}); else call(l.next, {film});
            if (p.number.size() == pause_after) for (int i = 0; i < 300; ++i) { nap(1000); mix_until(win32::now_ms() - begin); }
        }
        nap(300);
    }
    return p;
}
// Where a piece of sound is found again, in ms, and how alike the two are (1: the same).
std::pair<double, double> find(const std::vector<float>& in, const std::vector<float>& piece, size_t around, size_t reach) {
    std::pair<double, double> best{0, -1};
    const size_t n = piece.size() / 2;
    for (size_t at = around > reach ? around - reach : 0; at < around + reach && (at + n) * 2 <= in.size(); ++at) {
        double ab = 0, aa = 0, bb = 0;
        for (size_t i = 0; i < n; i += 3) { const double a = in[(at + i) * 2], b = piece[i * 2]; ab += a * b; aa += a * a; bb += b * b; }
        if (const double q = ab / std::sqrt(aa * bb + 1e-12); q > best.second) best = {(double(at) - double(around)) / 48, q};
    }
    return best;
}
} // namespace

// Which picture is shown when, and what is heard at that moment.
TEST_F(FilmCompare, TimeAndSound) {
    on_guest([&] {
        const auto theirs = original();
        if (!theirs) GTEST_SKIP() << "binkw32.dll is missing";
        const Library ours = native();
        thiscall(0x547fd0, ref<addr>(0x57ba0c));                // the music of the menu
        win32::mixer().close();                                 // from now on this thread is the sound card
        for (const auto& [film, length, pause] : {std::tuple{"kakerlake.bik", 5600u, 20u}, std::tuple{"intro_nix_s.bik", 4000u, 0u}, std::tuple{"intro_nix_s.bik", 3000u, 20u}}) {
            const addr sound = thiscall(0x54a5d0, ref<addr>(0x57ba0c));
            ASSERT_NE(sound, 0u);
            call(theirs->sound_system, {theirs->direct_sound, sound});
            // On a busy computer this thread may not wake up in time, which says nothing about the libraries: then once more.
            const auto played = [&, film, length, pause](const Library& l) {
                constexpr uint32_t kLate = 8;
                for (int attempt = 1;; ++attempt) {
                    const addr f = open(l, film);
                    Played p = play(l, f, length, pause);
                    call(l.close, {f});
                    if (p.overslept < kLate) return p;
                    if (attempt == 6) {
                        ADD_FAILURE() << film << ": the computer is too busy to measure this, repeat it alone; overslept by " << p.overslept << " ms";
                        return p;
                    }
                    std::cout << film << ": overslept by " << p.overslept << " ms, once more\n";
                }
            };
            const Played x = played(*theirs), y = played(ours);
            const size_t n = std::min(x.number.size(), y.number.size());
            EXPECT_LE(std::max(x.number.size(), y.number.size()) - n, 1u) << film;
            int latest = 0;
            for (size_t i = 0; i < n; ++i) {
                EXPECT_EQ(x.number[i], y.number[i]) << film << ", picture " << i;
                latest = std::max(latest, std::abs(int(x.ms[i]) - int(y.ms[i])));
            }
            std::cout << film << ": " << n << " pictures, the time differs by at most " << latest << " ms\n";
            EXPECT_LE(latest, 25) << film;
            if (std::string_view(film).starts_with("kakerlake")) continue;
            for (const size_t ms : {1500u, 2200u, 2600u}) {
                const std::vector<float> piece(y.sound.begin() + ptrdiff_t(ms * 96), y.sound.begin() + ptrdiff_t((ms + 200) * 96));
                const double level = std::accumulate(piece.begin(), piece.end(), 0.0, [](double s, float v) { return s + double(v) * v; });
                const auto [shift, alike] = find(x.sound, piece, ms * 48, 60 * 48);
                std::cout << "  sound at " << ms << " ms: " << shift << " ms apart, likeness " << alike << ", level " << level << "\n";
                EXPECT_GT(level, 1);
                EXPECT_LT(std::abs(shift), 12);
                EXPECT_GT(alike, 0.9);
            }
        }
    });
}

// The function that shows the next frame in a window: what it asks the library for and what it leaves behind.
TEST_F(FilmCompare, NextFrame) {
    on_guest([&] {
        const Installed installed([] { install_all(port::film_functions()); });
        const addr element = guest::alloc(0x100), image = guest::alloc(0x40), playback = guest::alloc(0x1c), film = guest::alloc(16), screen = guest::alloc(0x40), log = guest::alloc(0x1000);
        static addr record;
        record = log;
        static const auto write = [](Call& c, uint32_t what, uint32_t n) {
            uint32_t& used = ref<uint32_t>(record);
            ref<uint32_t>(record + 4 + 4 * used++) = what;
            for (uint32_t i = 0; i < n; ++i) ref<uint32_t>(record + 4 + 4 * used++) = c.args[i];
            c.r.eax = 0;
        };
        // The functions of the library, for both sides.
        constexpr std::pair<addr, const char*> kSlots[] = {{0x55c2a0, "_BinkDoFrame@4"}, {0x55c2a4, "_BinkCopyToBuffer@28"}, {0x55c2a8, "_BinkNextFrame@4"}, {0x55c2b4, "_BinkGoto@12"}};
        const addr recorders[] = {guest::make_thunk("decode", [](Call& c) { write(c, 1, 1); }, 4), guest::make_thunk("copy", [](Call& c) { write(c, 2, 7); }, 28),
                                  guest::make_thunk("next", [](Call& c) { write(c, 3, 1); ++ref<uint32_t>(c.args[0] + 12); }, 4), guest::make_thunk("goto", [](Call& c) { write(c, 4, 3); ref<uint32_t>(c.args[0] + 12) = 1; }, 12)};
        for (size_t i = 0; i < 4; ++i) { ref<addr>(kSlots[i].first) = recorders[i]; guest::export_symbol("binkw32", kSlots[i].second, recorders[i]); }
        const addr window = guest::alloc(sizeof(sim::gui::Window));     // the end of the film is an event of its window
        std::memset(ptr(window), 0, sizeof(sim::gui::Window));
        ref<sim::gui::Window>(window).menu = ptr<sim::gui::MenuSystem>(ref<addr>(0x57c5e0));
        ref<sim::gui::Window>(window).handler = 0x4ce950;
        for (int i = 0; i < 48; ++i) {
            const Comparison c = installed.compare([&] {
                ref<uint32_t>(element + 4) = 1234; ref<addr>(element + 8) = window; ref<addr>(element + 0x54) = image; ref<addr>(element + 0xb8) = playback;
                ref<uint32_t>(image + 4) = 640; ref<addr>(image + 0x18) = 0x12345678;
                ref<uint8_t>(screen + 0x18) = i % 2;
                ref<sim::FilmPlayback>(playback) = {ptr<sim::OpenFilm>(film), 0, 0, 0, i / 2 % 2, i / 4 % 4 == 3, i / 16 % 2};
                ref<sim::OpenFilm>(film) = {320, 200, 5, i % 3 + 3};
                thiscall(0x52bbc0, element, {screen, film});
                return ref<uint32_t>(log);
            });
            EXPECT_TRUE(c) << i << ": " << c;
            EXPECT_TRUE(c.original_result || i / 4 % 4 == 3) << i;
        }
    });
}

// The whole screen: windows, background, music, events and the end of the film. A recorder takes the place of the pass over the
// windows, because the time does not move in the copies; everything else runs.
TEST_F(FilmCompare, WholeScreen) {
    on_guest([&] {
        static struct Ports final : sim::FilmScreenPorts {
            sim::FilmScreenPorts& real = port::film_screen_ports();
            int32_t& playing() override { return real.playing(); }
            uint32_t& film_window() override { return real.film_window(); }
            uint32_t handler() override { return real.handler(); }
            void run_windows() override { thiscall(0x525a10, ref<addr>(0x57c5e0), {0}); }
            void nap() override { real.nap(); }
            bool program_ends() override { return real.program_ends(); }
            void show_pointer(bool on) override { thiscall(0x527d10, ref<addr>(0x57c5e0), {on}); }
        } ports;
        const Installed installed([] {
            sim::set_sound_ports(g_ports);
            sim::set_film_screen_ports(ports);                  // for the recorders below
            install_all(port::film_functions());
        });
        original_engine();
        static int passes, last;
        static addr sounds, film;
        replace(0x525a10, [](Call& c) {
            // The state of the menu at this moment decides what the user sees.
            const addr menu = c.r.ecx, window = ref<addr>(0x57df90);
            ref<uint32_t>(sounds + 4 * uint32_t(passes)) = (ref<addr>(menu + 0x1c4) != 0) | (window && ref<uint32_t>(window + 0x4c)) << 1 | uint32_t(ref<addr>(ref<addr>(kSoundObject) + 0xc) != 0) << 2;
            if (++passes == 3) for (const uint32_t e : {0x1eu, 0x1fu, 0u, 0x12u}) call(0x4ce950, {window, 0, e});
            if (passes == 5) call(0x4ce950, {window, 0, uint32_t(last)});
        }, 4);
        replace(0x527d10, [](Call& c) { ref<uint32_t>(sounds + 0x100) = ref<uint32_t>(sounds + 0x100) * 3 + c.args[0] + 1; }, 4); // the mouse pointer waits for another thread
        sounds = guest::alloc(0x200);
        film = name;
        sim::gui::MenuSystem& menu = sim::window_ports().menu();
        std::strcpy(ptr<char>(name), "clipsprite.spr");         // some window to lie behind the film
        const auto number = int32_t(menu.open(0, 100, ptr<char>(name), 0x4ce950));
        const addr behind = to_guest(menu.find(number));
        menu.show(number);
        for (const char* file : {"stat_bank.bik", "intro_nix_s.bik", "no such film.bik"}) for (const int event : {0x0e, 0x11, 0x13, 0x16, 0x1b}) for (const bool over : {false, true}) {
            if (over && event != 0x13) continue;
            std::strcpy(ptr<char>(film), file);
            const Comparison c = installed.compare([&] {
                passes = 0; last = event;
                ref<addr>(ref<addr>(kSoundObject) + 8) = original_engine();
                call(0x4ce9d0, {over ? behind : 0, film});
                return g_record.hash.value() * 8 + uint32_t(passes);
            });
            EXPECT_TRUE(c) << file << ' ' << event << ' ' << over << ": " << c;
            EXPECT_EQ(c.original_result % 8, 5u);
        }
    });
}
