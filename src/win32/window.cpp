// The game's window: a queue of messages between the application's thread and the one that opened it, and the state of keys and mouse. The numbers of
// the messages are those of Windows, which the game's own code uses.
#include "win32/internal.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <utility>

namespace pc2::win32 {
namespace {
enum : uint32_t {
    WM_ACTIVATE = 6, WM_SETFOCUS = 7, WM_CLOSE = 0x10, WM_ACTIVATEAPP = 0x1c, WM_NCACTIVATE = 0x86, WM_KEYDOWN = 0x100, WM_CHAR = 0x102, WM_SYSKEYDOWN = 0x104,
    WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_RBUTTONDOWN = 0x204, WM_MBUTTONDOWN = 0x207, WM_MOUSEWHEEL = 0x20a,
};
constexpr uint32_t kWindow = 0x20058;  // its number

std::mutex g_mutex;                    // guards everything below
std::condition_variable g_cv;
std::deque<Message> g_queue;
WindowHandler g_handler = nullptr;     // null: there is no window
uint32_t g_thread = 0;                 // that opened it
uint32_t g_buttons = 0;
int32_t g_mouse_x = 0, g_mouse_y = 0;
std::atomic<uint32_t> g_pointer{0x7f00};
std::array<std::atomic<bool>, 256> g_keys{};

uint32_t make_lparam(int32_t x, int32_t y) { return uint32_t(uint16_t(x)) | uint32_t(uint16_t(y)) << 16; }

void post(const Message& m) {
    {
        std::lock_guard k(g_mutex);
        if (!g_handler) return;
        // Windows creates one WM_MOUSEMOVE per retrieval however fast the mouse reports.
        if (m.message == WM_MOUSEMOVE && !g_queue.empty() && g_queue.back().message == WM_MOUSEMOVE) g_queue.back() = m;
        else g_queue.push_back(m);
    }
    g_cv.notify_all();
}

struct Point { int32_t x, y; };
uint32_t PostMessageA(uint32_t window, uint32_t m, uint32_t w, uint32_t l) {
    if (window != kWindow) return 0;
    post_message(m, w, l);
    return 1;
}
uint32_t ClientToScreen(uint32_t, Point*) { return 1; } // the window covers the whole screen of the game
uint32_t ScreenToClient(uint32_t, Point*) { return 1; }
uint32_t SetClassLongA(uint32_t, int32_t, uint32_t) { return 0; }    // for the pointer of a class of windows; ours has none
uint32_t LoadCursorA(uint32_t, uint32_t id) { return id; }
uint32_t SetCursorPos(int32_t x, int32_t y) {
    uint32_t buttons;
    { std::lock_guard k(g_mutex); g_mouse_x = x; g_mouse_y = y; buttons = g_buttons; }
    g_host->warp_mouse(x, y);
    post({WM_MOUSEMOVE, buttons, make_lparam(x, y), now_ms(), x, y}); // Windows reports programmatic moves too
    return 1;
}
uint32_t GetAsyncKeyState(uint32_t vk) { return key_down(vk) ? 0x8000 : 0; }
uint32_t MessageBeep(uint32_t) { return 1; }
} // namespace

uint32_t open_window(WindowHandler handle) {
    {
        std::lock_guard k(g_mutex);
        if (g_handler) { log::error(Cat::Compat, "there is a window already"); return 0; }
        g_handler = handle;
        g_thread = current_thread_id();
    }
    for (const uint32_t m : {WM_ACTIVATEAPP, WM_NCACTIVATE, WM_ACTIVATE}) handle(m, 1, 0);
    handle(WM_SETFOCUS, 0, 0);
    return kWindow;
}
void close_window() { std::lock_guard k(g_mutex); g_handler = nullptr; }
bool take_message(Message& m, uint32_t ms, uint32_t first, uint32_t last, bool remove) {
    std::unique_lock k(g_mutex);
    const auto find = [&] {
        if (current_thread_id() != g_thread) return false;
        const auto it = std::ranges::find_if(g_queue, [&](const Message& q) { return q.message >= first && q.message <= last; });
        if (it == g_queue.end()) return false;
        m = *it;
        if (remove) g_queue.erase(it);
        return true;
    };
    return find() || (ms && g_cv.wait_for(k, std::chrono::milliseconds(ms), find));
}
bool handle_message(uint32_t ms) {
    Message m;
    if (take_message(m, ms)) {
        WindowHandler handler;
        { std::lock_guard k(g_mutex); handler = g_handler; }
        if (handler) handler(m.message, m.first, m.second);
        return true;
    }
    return !has_exited();
}
uint32_t set_pointer(uint32_t id) {
    const uint32_t before = g_pointer.exchange(id);
    if (before != id) g_host->set_cursor(id);
    return before;
}

void post_message(uint32_t message, uint32_t first, uint32_t second) {
    int32_t x, y;
    { std::lock_guard k(g_mutex); x = g_mouse_x; y = g_mouse_y; }
    post({message, first, second, now_ms(), x, y});
}
void post_mouse_move(int x, int y) {
    uint32_t b;
    { std::lock_guard k(g_mutex); if (x == g_mouse_x && y == g_mouse_y) return; g_mouse_x = x; g_mouse_y = y; b = g_buttons; }
    post({WM_MOUSEMOVE, b, make_lparam(x, y), now_ms(), x, y});
}
void post_mouse_button(Button b, bool down, int x, int y) {
    constexpr uint32_t masks[] = {1, 2, 0x10}, first[] = {WM_LBUTTONDOWN, WM_RBUTTONDOWN, WM_MBUTTONDOWN}, vks[] = {1, 2, 4};
    const int i = int(b);
    uint32_t state;
    { std::lock_guard k(g_mutex); g_buttons = down ? g_buttons | masks[i] : g_buttons & ~masks[i]; state = g_buttons; g_mouse_x = x; g_mouse_y = y; }
    g_keys[vks[i]] = down;
    post({first[i] + (down ? 0 : 1), state, make_lparam(x, y), now_ms(), x, y});
}
void post_mouse_wheel(int delta, int x, int y) {
    uint32_t b; { std::lock_guard k(g_mutex); b = g_buttons; }
    post({WM_MOUSEWHEEL, uint32_t(uint16_t(int16_t(delta))) << 16 | b, make_lparam(x, y), now_ms(), x, y});
}
void post_key(uint32_t vk, uint32_t scan, bool extended, bool down, bool repeat) {
    if (vk >= 256) return;
    const bool alt = g_keys[0x12] && !g_keys[0x11];
    g_keys[vk] = down;
    const bool sys = alt || vk == 0x12;
    const uint32_t l = 1 | (scan & 0xff) << 16 | uint32_t(extended) << 24 | uint32_t(alt) << 29 | uint32_t(repeat || !down) << 30 | uint32_t(!down) << 31;
    post_message((sys ? WM_SYSKEYDOWN : WM_KEYDOWN) + (down ? 0u : 1u), vk, l);
    // Control characters are not text input, but TranslateMessage would have produced them.
    if (down && !sys && (vk == 8 || vk == 9 || vk == 13 || vk == 27)) post_message(WM_CHAR, vk, l);
}
void post_text(std::string_view utf8) {
    for (const char c : to_cp1252(utf8)) if (uint8_t(c) >= 32) post_message(WM_CHAR, uint8_t(c), 1);
}
void post_control_char(uint32_t c) { post_message(WM_CHAR, c, 1); }
void post_focus(bool focused) {
    if (!focused) for (auto& k : g_keys) k = false;
    // The game must not see a deactivation: it would stop presenting while the simulation continues (0x5244f5).
    if (focused) post_message(WM_ACTIVATEAPP, 1, 0);
}
void post_close() { post_message(WM_CLOSE, 0, 0); }
bool key_down(uint32_t vk) { return vk < 256 && g_keys[vk]; }

void export_window() {
    constexpr const char* u = "user32";
    PC2_EXPORT(u, PostMessageA); PC2_EXPORT(u, ClientToScreen); PC2_EXPORT(u, ScreenToClient); PC2_EXPORT(u, SetClassLongA); PC2_EXPORT(u, LoadCursorA); PC2_EXPORT(u, SetCursorPos);
    PC2_EXPORT(u, GetAsyncKeyState); PC2_EXPORT(u, MessageBeep);
}
} // namespace pc2::win32
