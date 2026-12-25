// The original's way to its window: classes, procedures and sent messages, on top of the queue of src/win32/window.cpp.
#include "system.h"
#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>
#include <utility>

namespace pc2::win32 {
namespace {
enum : uint32_t {
    WM_CREATE = 1, WM_DESTROY = 2, WM_MOVE = 3, WM_SIZE = 5, WM_ACTIVATE = 6, WM_SETFOCUS = 7, WM_KILLFOCUS = 8, WM_SETTEXT = 0xc, WM_PAINT = 0xf, WM_CLOSE = 0x10,
    WM_QUIT = 0x12, WM_ERASEBKGND = 0x14, WM_SHOWWINDOW = 0x18, WM_ACTIVATEAPP = 0x1c, WM_SETCURSOR = 0x20, WM_NCCREATE = 0x81, WM_NCDESTROY = 0x82, WM_NCACTIVATE = 0x86,
    WM_KEYDOWN = 0x100, WM_KEYUP = 0x101, WM_CHAR = 0x102, WM_SYSKEYDOWN = 0x104, WM_SYSKEYUP = 0x105,
    WM_MOUSEMOVE = 0x200, WM_LBUTTONDOWN = 0x201, WM_RBUTTONDOWN = 0x204, WM_MBUTTONDOWN = 0x207, WM_MOUSEWHEEL = 0x20a,
};
struct Msg { uint32_t hwnd, message, wparam, lparam, time; int32_t x, y; };
static_assert(sizeof(Msg) == 28);
struct Sent { uint32_t message, wparam, lparam, result = 0; bool done = false; };

struct WndClass { uint32_t style; addr proc; int32_t cls_extra, wnd_extra; uint32_t instance, icon, cursor, brush; addr menu, name; };
struct Class { WndClass c; std::string name; };
struct Window { uint32_t hwnd = 0, thread = 0; Class* cls = nullptr; int32_t x = 0, y = 0, w = 0, h = 0; uint32_t style = 0, ex_style = 0, user_data = 0; bool visible = false; };

std::mutex g_mutex;                    // guards everything below
std::condition_variable g_cv;          // a sent message is done
std::map<std::string, std::unique_ptr<Class>> g_classes;
Window g_window;                       // of a class of the original; when native code has opened the window, hwnd is 0
std::atomic<uint32_t> g_hwnd{0};
uint32_t g_update = 0;                 // the window needs WM_PAINT
uint32_t g_capture = 0;
constexpr uint32_t kDesktop = 0x10014, kDc = 0x31001;
constexpr uint32_t kSent = 0xffff0000; // in the queue of the window: another thread waits for the result of a message

uint32_t make_lparam(int32_t x, int32_t y) { return uint32_t(uint16_t(x)) | uint32_t(uint16_t(y)) << 16; }

uint32_t call_proc(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l) {
    addr proc = 0;
    { std::lock_guard k(g_mutex); if (hwnd == g_window.hwnd && g_window.cls) proc = g_window.cls->c.proc; }
    return proc ? call(proc, {hwnd, m, w, l}) : 0;
}
void run_sent() {
    for (Message m; take_message(m, 0, kSent, kSent);) {
        Sent& s = *reinterpret_cast<Sent*>(uint64_t(m.second) << 32 | m.first);
        s.result = call_proc(g_hwnd, s.message, s.wparam, s.lparam);
        { std::lock_guard k(g_mutex); s.done = true; }
        g_cv.notify_all();
    }
}
bool next(Msg* out, uint32_t lo, uint32_t hi, bool remove) {
    if (!lo && !hi) hi = kSent - 1;
    if (Message m; take_message(m, 0, lo, hi, remove)) { *out = {m.message == WM_QUIT ? 0 : g_hwnd.load(), m.message, m.first, m.second, m.time, m.x, m.y}; return true; }
    std::lock_guard k(g_mutex);
    if (!g_update || g_window.thread != current_thread_id() || lo > WM_PAINT || hi < WM_PAINT) return false;
    *out = {g_window.hwnd, WM_PAINT, 0, 0, now_ms(), 0, 0};
    return true;
}
void wait_for_message() { if (Message m; !take_message(m, 100, 0, ~0u, false) && current_thread_id() != g_window.thread) std::this_thread::sleep_for(std::chrono::milliseconds(100)); }

uint32_t PeekMessageA(Msg* out, uint32_t, uint32_t lo, uint32_t hi, uint32_t flags) {
    run_sent();
    return next(out, lo, hi, flags & 1);
}
int32_t GetMessageA(Msg* out, uint32_t, uint32_t lo, uint32_t hi) {
    for (;;) {
        run_sent();
        if (next(out, lo, hi, true)) return out->message != WM_QUIT;
        if (has_exited()) { *out = {}; out->message = WM_QUIT; return 0; }
        wait_for_message();
    }
}
uint32_t WaitMessage() {
    if (!has_exited()) wait_for_message();
    return 1;
}
uint32_t TranslateMessage(const Msg* m) { return m->message == WM_KEYDOWN || m->message == WM_SYSKEYDOWN; } // characters come from post_text
uint32_t DispatchMessageA(const Msg* m) { return m->hwnd ? call_proc(m->hwnd, m->message, m->wparam, m->lparam) : 0; }
uint32_t SendMessageA(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t l) {
    if (!hwnd || hwnd != g_hwnd) return 0;
    uint32_t thread;
    { std::lock_guard k(g_mutex); thread = g_window.thread; }
    if (thread == current_thread_id()) return call_proc(hwnd, m, w, l);
    auto* const s = new Sent{m, w, l};
    const auto at = uint64_t(reinterpret_cast<uintptr_t>(s));
    post_message(kSent, uint32_t(at), uint32_t(at >> 32));
    std::unique_lock k(g_mutex);
    while (!s->done) {
        if (has_exited()) return 0;             // the receiver may still look at it
        g_cv.wait_for(k, std::chrono::milliseconds(100));
    }
    const uint32_t result = s->result;
    delete s;
    return result;
}
void PostQuitMessage(uint32_t code) { post_message(WM_QUIT, code, 0); }

uint32_t RegisterClassA(const WndClass* c) {
    std::lock_guard k(g_mutex);
    auto cls = std::make_unique<Class>(Class{*c, ptr<char>(c->name)});
    g_classes[cls->name] = std::move(cls);
    return 0xc001;
}
uint32_t UnregisterClassA(const char*, uint32_t) { return 1; }
uint32_t CreateWindowExA(uint32_t ex, const char* cls, const char* title, uint32_t style, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t, uint32_t, uint32_t instance, uint32_t param) {
    // The original shows its window itself, after this; until then it gets no messages from the application.
    const uint32_t hwnd = open_window([](uint32_t, uint32_t, uint32_t) {});
    {
        std::lock_guard k(g_mutex);
        const auto it = to_guest(cls) < 0x10000 ? g_classes.end() : g_classes.find(cls);
        if (it == g_classes.end() || !hwnd) { log::error(Cat::Compat, "unsupported CreateWindowExA"); set_last_error(1407); return 0; }
        g_window = {hwnd, current_thread_id(), it->second.get(), x, y, w, h, style, ex};
        g_hwnd = hwnd;
    }
    const uint32_t cs[12] = {param, instance, 0, 0, uint32_t(h), uint32_t(w), uint32_t(y), uint32_t(x), style, to_guest(title), to_guest(cls), ex};
    const addr block = alloc(sizeof cs);
    std::memcpy(ptr(block), cs, sizeof cs);
    const bool ok = call_proc(hwnd, WM_NCCREATE, 0, block) && int32_t(call_proc(hwnd, WM_CREATE, 0, block)) != -1;
    guest::free(block);
    if (!ok) { close_window(); std::lock_guard k(g_mutex); g_window = {}; g_hwnd = 0; return 0; }
    call_proc(hwnd, WM_SIZE, 0, make_lparam(w, h));
    call_proc(hwnd, WM_MOVE, 0, make_lparam(x, y));
    return hwnd;
}
void activate(uint32_t hwnd, bool on) {
    call_proc(hwnd, WM_ACTIVATEAPP, on, 0);
    call_proc(hwnd, WM_NCACTIVATE, on, 0);
    call_proc(hwnd, WM_ACTIVATE, on, 0);
    call_proc(hwnd, on ? WM_SETFOCUS : WM_KILLFOCUS, 0, 0);
}
uint32_t ShowWindow(uint32_t hwnd, uint32_t how) {
    if (hwnd != g_hwnd || !hwnd) return 0;
    bool was, now = how != 0;
    { std::lock_guard k(g_mutex); was = std::exchange(g_window.visible, now); if (now && !was) g_update = 1; }
    if (now && !was) { call_proc(hwnd, WM_SHOWWINDOW, 1, 0); activate(hwnd, true); }
    return was;
}
uint32_t DestroyWindow(uint32_t hwnd) {
    if (hwnd != g_hwnd || !hwnd) return 0;
    call_proc(hwnd, WM_DESTROY, 0, 0);
    call_proc(hwnd, WM_NCDESTROY, 0, 0);
    close_window();
    std::lock_guard k(g_mutex);
    g_window = {}; g_hwnd = 0; g_update = 0;
    return 1;
}
uint32_t DefWindowProcA(uint32_t hwnd, uint32_t m, uint32_t w, uint32_t) {
    switch (m) {
    case WM_NCCREATE: case WM_ERASEBKGND: case WM_NCACTIVATE: return 1;
    case WM_CLOSE: DestroyWindow(hwnd); return 0;
    case WM_PAINT: { std::lock_guard k(g_mutex); g_update = 0; return 0; }
    case WM_SYSKEYDOWN: if (w == 0x73) post_message(WM_CLOSE, 0, 0); return 0;
    default: return 0;
    }
}
struct WinRect { int32_t left, top, right, bottom; };
struct PaintStruct { uint32_t hdc, erase; WinRect rc; uint32_t rest[10]; };
uint32_t BeginPaint(uint32_t, PaintStruct* p) {
    std::lock_guard k(g_mutex);
    *p = {kDc, 0, {0, 0, g_window.w, g_window.h}, {}};
    g_update = 0;
    return kDc;
}
uint32_t EndPaint(uint32_t, const PaintStruct*) { return 1; }
uint32_t GetUpdateRect(uint32_t, WinRect* r, uint32_t) { std::lock_guard k(g_mutex); if (r) *r = g_update ? WinRect{0, 0, g_window.w, g_window.h} : WinRect{}; return g_update; }
uint32_t UpdateWindow(uint32_t hwnd) { bool need; { std::lock_guard k(g_mutex); need = g_update; } if (need && hwnd == g_hwnd) SendMessageA(hwnd, WM_PAINT, 0, 0); return 1; }
uint32_t GetWindowRect(uint32_t hwnd, WinRect* r) {
    std::lock_guard k(g_mutex);
    *r = hwnd == g_window.hwnd && hwnd ? WinRect{g_window.x, g_window.y, g_window.x + g_window.w, g_window.y + g_window.h} : WinRect{0, 0, g_options.screen_width, g_options.screen_height};
    return 1;
}
uint32_t GetClientRect(uint32_t hwnd, WinRect* r) { GetWindowRect(hwnd, r); r->right -= r->left; r->bottom -= r->top; r->left = r->top = 0; return 1; }
uint32_t MoveWindow(uint32_t hwnd, int32_t x, int32_t y, int32_t w, int32_t h, uint32_t) { std::lock_guard k(g_mutex); if (hwnd == g_window.hwnd) { g_window.x = x; g_window.y = y; g_window.w = w; g_window.h = h; } return 1; }
uint32_t SetWindowPos(uint32_t, uint32_t, int32_t, int32_t, int32_t, int32_t, uint32_t) { return 1; }
uint32_t SetWindowTextA(uint32_t, const char*) { return 1; }
uint32_t GetWindowLongA(uint32_t hwnd, int32_t i) {
    std::lock_guard k(g_mutex);
    if (hwnd != g_window.hwnd) return 0;
    return i == -21 ? g_window.user_data : i == -16 ? g_window.style : i == -20 ? g_window.ex_style : i == -4 && g_window.cls ? g_window.cls->c.proc : 0;
}
uint32_t SetWindowLongA(uint32_t hwnd, int32_t i, uint32_t v) {
    std::lock_guard k(g_mutex);
    if (hwnd != g_window.hwnd) return 0;
    switch (i) { case -21: return std::exchange(g_window.user_data, v); case -16: return std::exchange(g_window.style, v); case -20: return std::exchange(g_window.ex_style, v); case -4: return g_window.cls ? std::exchange(g_window.cls->c.proc, v) : 0; default: return 0; }
}
uint32_t SetClassLongA(uint32_t hwnd, int32_t i, uint32_t v) {
    std::lock_guard k(g_mutex);
    if (hwnd != g_window.hwnd || !g_window.cls) return 0;
    if (i == -12) return std::exchange(g_window.cls->c.cursor, v);
    if (i == -24) return std::exchange(g_window.cls->c.proc, v);
    return 0;
}
uint32_t GetDlgItem(uint32_t, uint32_t) { return 0; }
uint32_t GetDesktopWindow() { return kDesktop; }
uint32_t GetForegroundWindow() { return g_hwnd; }
uint32_t SetForegroundWindow(uint32_t) { return 1; }
uint32_t SetFocus(uint32_t) { return g_hwnd; }
uint32_t IsWindowVisible(uint32_t hwnd) { std::lock_guard k(g_mutex); return hwnd == g_window.hwnd && g_window.visible; }
uint32_t IsIconic(uint32_t) { return 0; }
uint32_t GetWindow(uint32_t, uint32_t) { return 0; }
uint32_t GetTopWindow(uint32_t) { return g_hwnd; }
uint32_t GetSystemMenu(uint32_t, uint32_t) { return 0x41001; }
uint32_t CheckMenuItem(uint32_t, uint32_t, uint32_t) { return 0; }
uint32_t GetDC(uint32_t) { return kDc; }
uint32_t ReleaseDC(uint32_t, uint32_t) { return 1; }
uint32_t GetSystemMetrics(uint32_t i) { return i == 0 ? uint32_t(g_options.screen_width) : i == 1 ? uint32_t(g_options.screen_height) : i == 19 ? 1 : 0; }
uint32_t SetRect(WinRect* r, int32_t a, int32_t b, int32_t c, int32_t d) { if (!r) return 0; *r = {a, b, c, d}; return 1; } // the sprite cursor passes NULL (0x51ed46)
uint32_t SetCapture(uint32_t hwnd) { return std::exchange(g_capture, hwnd); }
uint32_t ReleaseCapture() { g_capture = 0; return 1; }
uint32_t SetCursor(uint32_t c) { return set_pointer(c); }
int32_t ShowCursor(uint32_t show) { static std::atomic<int32_t> n{0}; return show ? ++n : --n; }
uint32_t MessageBoxA(uint32_t, const char* text, const char* caption, uint32_t flags) { return uint32_t(g_host->message_box(to_utf8(text), caption ? to_utf8(caption) : "Pizza Connection 2", flags)); }
uint32_t GetActiveWindow() { return g_hwnd; }
uint32_t GetLastActivePopup(uint32_t hwnd) { return hwnd; }
} // namespace

void register_user32() {
    constexpr const char* u = "user32";
    PC2_EXPORT(u, PeekMessageA); PC2_EXPORT(u, GetMessageA); PC2_EXPORT(u, WaitMessage); PC2_EXPORT(u, TranslateMessage); PC2_EXPORT(u, DispatchMessageA);
    PC2_EXPORT(u, SendMessageA); PC2_EXPORT(u, PostQuitMessage); PC2_EXPORT(u, RegisterClassA); PC2_EXPORT(u, UnregisterClassA);
    PC2_EXPORT(u, CreateWindowExA); PC2_EXPORT(u, ShowWindow); PC2_EXPORT(u, DestroyWindow); PC2_EXPORT(u, DefWindowProcA); PC2_EXPORT(u, BeginPaint); PC2_EXPORT(u, EndPaint);
    PC2_EXPORT(u, GetUpdateRect); PC2_EXPORT(u, UpdateWindow); PC2_EXPORT(u, GetWindowRect); PC2_EXPORT(u, GetClientRect);
    PC2_EXPORT(u, MoveWindow); PC2_EXPORT(u, SetWindowPos); PC2_EXPORT(u, SetWindowTextA); PC2_EXPORT(u, GetWindowLongA); PC2_EXPORT(u, SetWindowLongA); PC2_EXPORT(u, SetClassLongA);
    PC2_EXPORT(u, GetDlgItem); PC2_EXPORT(u, GetDesktopWindow); PC2_EXPORT(u, GetForegroundWindow); PC2_EXPORT(u, SetForegroundWindow); PC2_EXPORT(u, SetFocus); PC2_EXPORT(u, IsWindowVisible);
    PC2_EXPORT(u, IsIconic); PC2_EXPORT(u, GetWindow); PC2_EXPORT(u, GetTopWindow); PC2_EXPORT(u, GetSystemMenu); PC2_EXPORT(u, CheckMenuItem); PC2_EXPORT(u, GetDC); PC2_EXPORT(u, ReleaseDC);
    PC2_EXPORT(u, GetSystemMetrics); PC2_EXPORT(u, SetRect); PC2_EXPORT(u, SetCapture); PC2_EXPORT(u, ReleaseCapture); PC2_EXPORT(u, SetCursor); PC2_EXPORT(u, ShowCursor);
    PC2_EXPORT(u, MessageBoxA); PC2_EXPORT(u, GetActiveWindow); PC2_EXPORT(u, GetLastActivePopup);
}
} // namespace pc2::win32
