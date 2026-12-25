#include "port/films.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/replacement.h"
#include "sim/film_playback.h"
#include "sim/film_screen.h"
#include "sim/sound.h"
#include "video/film.h"
#include "win32/files.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kSound = 0x57ba0c, kTellWindow = 0x5301c0;
constexpr uint32_t kFilmEnded = 0x13;                       // event
// Flags of a copy
constexpr uint32_t kPixelFormat = 0xff, k565 = 10, kDoubled = 0x40000000;

struct Film {                                   // in the program's memory; it only knows the first part
    sim::OpenFilm seen;
    uint32_t file;
    uint32_t reserved;
    uint64_t player;                            // video::Film
    video::Film& play() const { return *reinterpret_cast<video::Film*>(player); }
    void update() { seen.number = play().number(); }
};

bool sound_is_on() { const addr s = ref<addr>(kSound); return s && ref<sim::Sound>(s).on(); }

uint32_t BinkOpen(uint32_t file, uint32_t) {    // the film begins at the position of the file
    std::string error = "there is no such file";
    const auto place = win32::file_place(file);
    auto player = place ? video::Film::open(place->descriptor, place->position, sound_is_on() ? &win32::mixer() : nullptr, error) : nullptr;
    const addr memory = player ? alloc(sizeof(Film)) : 0;
    if (!memory) {
        log::error(win32::Cat::Compat, "a film cannot be played: {}", error);
        if (place) handles().close(file);
        return 0;
    }
    const video::FilmFormat& f = player->format();
    ref<Film>(memory) = {{f.width, f.height, f.frames, 1}, file, 0, reinterpret_cast<uintptr_t>(player.release())};
    return memory;
}
void BinkClose(Film* f) {
    delete &f->play();
    handles().close(f->file);
    guest::free(to_guest(f));
}
uint32_t BinkDoFrame(Film* f) { f->play().decode(); return 0; }
uint32_t BinkCopyToBuffer(Film* f, uint8_t* to, uint32_t row_bytes, uint32_t, uint32_t x, uint32_t y, uint32_t flags) {
    auto* const first = reinterpret_cast<uint16_t*>(to + y * row_bytes + x * 2);
    f->play().copy(first, int(row_bytes / 2), (flags & kPixelFormat) == k565, flags & kDoubled ? 2 : 1);
    return 0;
}
void BinkNextFrame(Film* f) { f->play().advance(); f->update(); }
uint32_t BinkWait(Film* f) { return f->play().early(); }
void BinkGoto(Film* f, uint32_t, uint32_t) { f->play().restart(); f->update(); } // the game only ever wants the first frame
// Films find their way to the mixer themselves.
uint32_t BinkOpenDirectSound(uint32_t) { return 0; }
uint32_t BinkSetSoundSystem(uint32_t, uint32_t) { return 1; }

// The element of a window that shows a film, and its picture.
struct Element : sim::Object {
    uint32_t& id() { return field<uint32_t>(0x04); }
    uint32_t& window() { return field<uint32_t>(0x08); }
    addr& picture() { return field<addr>(0x54); }
    sim::FilmPlayback& film() { return *field<sim::Ptr<sim::FilmPlayback>>(0xb8); }
};
struct Frames final : sim::FilmFrames {
    Element& element;
    const bool six_bits_of_green;
    Frames(Element& e, bool six) : element(e), six_bits_of_green(six) {}
    void decode(sim::OpenFilm& f) override { library("_BinkDoFrame@4", {to_guest(&f)}); }
    void show(sim::OpenFilm& f, bool doubled) override {
        constexpr uint32_t k555 = 9, kWholePicture = 0x80000;
        const addr p = element.picture(), pixels = ref<addr>(p + 0x18);
        const uint32_t row = ref<uint32_t>(p + 4) * 2;
        library("_BinkCopyToBuffer@28", {to_guest(&f), pixels, row, uint32_t(f.height), 0, 0, (six_bits_of_green ? k565 : k555) | (doubled ? kDoubled : 0) | kWholePicture});
    }
    void advance(sim::OpenFilm& f) override { library("_BinkNextFrame@4", {to_guest(&f)}); }
    void rewind(sim::OpenFilm& f) override { library("_BinkGoto@12", {to_guest(&f), 1, 0}); }
    void ended() override { thiscall(kTellWindow, element.window(), {element.id(), kFilmEnded, 0}); }
private:
    static void library(const char* function, std::initializer_list<uint32_t> args) { call(find_export("binkw32", function), args); }
};
void show_frame(Call& c) { // (screen, film)
    Frames frames(ref<Element>(c.r.ecx), ref<uint8_t>(c.args[0] + 0x18) != 0);
    sim::show_next_frame(frames.element.film(), frames);
}

// ---- the whole screen ------------------------------------------------------------------------------------------
constexpr addr kMenu = 0x57c5e0, kPlaying = 0x56b40c, kFilmWindow = 0x57df90, kEmptySkin = 0x56b410, kFilmEvent = 0x4ce950, kQuit = 0x57c0d8;
constexpr addr kSleep = 0x55c08c, kWaitForSingleObject = 0x55c090;      // imports
struct Screen final : sim::FilmScreenPorts {
    template <class... A> static uint32_t menu(addr method, A... args) { return thiscall(method, ref<addr>(kMenu), {uint32_t(args)...}); }
    static uint32_t text(const char* s) { return to_guest(std::strcpy(&scratch<char>(), s)); }
    sim::Sound& sound() override { return ref<sim::Sound>(ref<addr>(kSound)); }
    int32_t& playing() override { return ref<int32_t>(kPlaying); }
    uint32_t& film_window() override { return ref<uint32_t>(kFilmWindow); }
    uint32_t black_picture() override {
        const addr p = thiscall(0x537230, call(0x54e221, {0x11c}), {800, 600, 16});
        thiscall(0x5374b0, p);
        return p;
    }
    uint32_t open_window() override { return menu(0x523bb0, 0, 100, kEmptySkin, kFilmEvent); }
    uint32_t window(uint32_t number) override { return menu(0x528040, number, 0); }
    uint32_t number(uint32_t w) override { return menu(0x5260e0, w); }
    void show(uint32_t number) override { menu(0x523d60, number); }
    void hide(uint32_t number) override { menu(0x523f10, number); }
    void close(uint32_t w) override { menu(0x526700, w); }
    void add_film(uint32_t w, int32_t id, int32_t x, int32_t y, const char* file) override { thiscall(0x531bb0, w, {uint32_t(id), uint32_t(x), uint32_t(y), in_program(file), 1}); }
    void start_film(uint32_t w, int32_t id) override { thiscall(0x531c40, w, {uint32_t(id), 0}); }
    void set_background(uint32_t picture) override { menu(0x523900, picture); }
    void drop_background() override { menu(0x5238c0); }
    void run_windows() override { menu(0x525a10, 0); }
    void nap() override { call(ref<addr>(kSleep), {1}); }
    bool program_ends() override { return !call(ref<addr>(kWaitForSingleObject), {ref<addr>(kQuit), 0}); }
    void show_pointer(bool on) override { menu(0x527d10, on); }
private:
    static uint32_t in_program(const char* s) { return reinterpret_cast<uintptr_t>(s) < kArenaEnd ? to_guest(s) : text(s); }
} g_screen;

constexpr Replacement kFunctions[] = {
    {0x52bbc0, "show film frame", {0x56, 0x8b, 0xf1, 0x8b, 0x86}, show_frame, 8, true},
    {0x4ce720, "film of defeat", {0x56, 0xc7, 0x05, 0x0c, 0xb4}, [](Call& c) { sim::play_defeat(c.args[0]); }, 0, true},
    {0x4ce950, "event of film", {0x8b, 0x44, 0x24, 0x0c, 0x83}, [](Call& c) { sim::film_event(c.args[0], c.args[1], c.args[2]); }, 0, true},
    {0x4ce9d0, "play film", {0x6a, 0xff, 0x68, 0xeb, 0x8c}, [](Call& c) { sim::play_film(c.args[0], ptr<char>(c.args[1])); }, 0, true},
};
} // namespace

sim::FilmScreenPorts& film_screen_ports() { return g_screen; }
std::span<const Replacement> film_functions() { return kFunctions; }
void install_films() {
    sim::set_film_screen_ports(g_screen);
    install(kFunctions);
}
void provide_films() {
#define PC2_FILM(function, name) export_symbol("binkw32", name, stdcall_thunk<function>(#function))
    PC2_FILM(BinkOpen, "_BinkOpen@8");
    PC2_FILM(BinkClose, "_BinkClose@4");
    PC2_FILM(BinkDoFrame, "_BinkDoFrame@4");
    PC2_FILM(BinkCopyToBuffer, "_BinkCopyToBuffer@28");
    PC2_FILM(BinkNextFrame, "_BinkNextFrame@4");
    PC2_FILM(BinkWait, "_BinkWait@4");
    PC2_FILM(BinkGoto, "_BinkGoto@12");
    PC2_FILM(BinkOpenDirectSound, "_BinkOpenDirectSound@4");
    PC2_FILM(BinkSetSoundSystem, "_BinkSetSoundSystem@8");
#undef PC2_FILM
}
} // namespace pc2::port
