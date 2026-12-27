// The screen, the messages of the game's window, and the functions of the window system that work with both.
#include "port/screen.h"
#include <cstring>
#include <mutex>
#include "game/game.h"
#include "game/internal.h"
#include "mirror/mirror.h"
#include "port/port.h"
#include "sim/game.h"
#include "sim/gui_cursor.h"
#include "sim/gui_tooltip.h"
#include "sim/host.h"
#include "sim/map_view.h"
#include "sim/screen.h"
#include "sim/surface.h"
#include "win32/internal.h"

namespace pc2::port {
using namespace guest;
using sim::gui::InputMessage;
using sim::gui::MenuSystem;
using sim::gui::Tooltip;
namespace {
// The pictures are in the memory of the original program, because it draws, too. The game draws on one, and what is shown is a copy of
// it: src/mirror tells the two apart by their address.
class Screen final : public sim::ScreenHost {
public:
    Picture picture() override { return {drawn(), width(), height(), width() * 2}; }
    void show() override {
        const addr game = ref<addr>(game::kGame);
        holds_ = game && sim::waits_for_map(ref<sim::Game>(game));
        if (holds_) return;                                 // what is seen stays: a town without its map is black
        std::memcpy(shown(), drawn(), bytes());
        present();
    }
    void show(const sim::Rect& r) override {
        if (holds_) return;                                 // the whole new picture comes first
        for (int32_t y = r.top; y < r.bottom; ++y) {
            const size_t at = size_t(y) * size_t(width()) + size_t(r.left);
            std::memcpy(shown() + at, drawn() + at, size_t(r.right - r.left) * 2);
        }
        present();
    }
    void show_pointer(Pointer p) override {
        constexpr uint32_t kCursors[] = {0, kArrow, kHourglass};
        win32::set_pointer(kCursors[int(p)]);
    }
private:
    static constexpr uint32_t kArrow = 0x7f00, kHourglass = 0x7f02;         // numbers of Windows
    static int32_t width() { return win32::g_options.screen_width; }
    static int32_t height() { return win32::g_options.screen_height; }
    static size_t bytes() { return size_t(width()) * size_t(height()) * 2; }
    uint16_t* drawn() {
        static const addr pictures = alloc_pages(2 * bytes());
        return ptr<uint16_t>(pictures);
    }
    uint16_t* shown() { return drawn() + bytes() / 2; }
    bool holds_ = false;
    void present() {
        mirror::publish_frame(shown(), width(), height(), width(), game::current_view());
        win32::g_host->present({shown(), width(), height(), width()});
    }
} g_screen;

MenuSystem* g_receiver = nullptr;
std::recursive_mutex g_receiving;       // at the end the game deletes the menu system. In the original the thread of the window can still be at work in it then

template <class T> T& self(Call& c) { return ref<T>(c.r.ecx); }
template <class T> void deleting(Call& c) {
    self<T>(c).destroy();
    if (c.args[0] & 1) sim::host().release(&self<T>(c));
    c.r.eax = c.r.ecx;
}
constexpr Replacement kFunctions[] = {
    native<&sim::Surface::draw_on_screen>(0x538f60, "draw on the screen", {0x56, 0x6a, 0x01, 0x8b, 0xf1}),
    {0x538da0, "show part of the screen", {0x83, 0xec, 0x28, 0x8b, 0x44}, [](Call& c) { const auto* const a = reinterpret_cast<const int32_t*>(c.args); self<sim::Surface>(c).show_part(a[0], a[1], a[2], a[3]); }, 24, true},
    native<&sim::Surface::show_picture>(0x539860, "show the screen", {0xa1, 0xfc, 0x44, 0x58, 0x00}),
    native<&MenuSystem::begin_picture>(0x523e20, "begin picture", {0x51, 0x56, 0x8b, 0xf1, 0x8b}),
    native<&MenuSystem::present>(0x5243c0, "draw and show windows", {0xa1, 0xd8, 0xc0, 0x57, 0x00}),
    {0x526e80, "make windows active", {0xa1, 0xd8, 0xc0, 0x57, 0x00}, [](Call& c) { self<MenuSystem>(c).set_active(c.args[0] != 0); }, 4, true},
    {0x527d10, "show pointer", {0x8b, 0x44, 0x24, 0x04, 0x53}, [](Call& c) { self<MenuSystem>(c).show_pointer(c.args[0] != 0); }, 4, true},
    {0x523590, "delete menu system", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<MenuSystem>, 4, true},
    native<&MenuSystem::destroy>(0x5235b0, "end menu system", {0x6a, 0xff, 0x68, 0xbc, 0xa6}),
    {0x52e4b0, "create hints", {0x56, 0x8b, 0xf1, 0xb9, 0x0a}, [](Call& c) { self<Tooltip>(c).create(ref<sim::Surface>(c.args[0]), ref<MenuSystem>(c.args[1])); c.r.eax = c.r.ecx; }, 8, true},
    {0x52e510, "delete hints", {0x56, 0x8b, 0xf1, 0xe8, 0x18}, deleting<Tooltip>, 4, true},
    native<&sim::gui::Cursor::destroy>(0x51ea00, "end cursor", {0xc7, 0x41, 0x14, 0x00, 0x00}),
};
} // namespace

std::span<const Replacement> screen_functions() { return kFunctions; }
void set_message_receiver(MenuSystem* m) {
    const std::lock_guard lock(g_receiving);
    g_receiver = m;
}
void handle_window_message(uint32_t message, uint32_t first, uint32_t second) {
    constexpr uint32_t kSetPointer = 0x400;                 // original code asks for another pointer of the mouse this way
    if (message == kSetPointer) { win32::set_pointer(second); return; }
    const std::lock_guard lock(g_receiving);
    if (!g_receiver) return;
    g_receiver->receive({int32_t(message), first, second});
    game::input_arrived();
}
void connect_screen() { sim::set_screen_host(g_screen); }
void install_screen() {
    connect_screen();
    install(kFunctions);
}
} // namespace pc2::port
