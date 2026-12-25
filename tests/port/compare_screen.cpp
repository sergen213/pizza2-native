// The window system's beginning and end, its pictures on the screen, and the messages of the game's window.
#include "file_access.h"
#include "installed.h"
#include "port/screen.h"
#include "port/start.h"
#include "port/toolkit.h"
#include "sim/gui_menu.h"
#include "sim/gui_tooltip.h"
#include "sim/program.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::call, guest::ptr, guest::ref, guest::thiscall;
using sim::gui::InputMessage;
using sim::gui::MenuSystem;
constexpr addr kMenu = 0x57c5e0, kWindow = 0x57c5d0, kFocus = 0x584504, kPopup = 0x523800, kPopupColours = 0x5237e0;

class ScreenCompare : public Compare {
protected:
    static MenuSystem& menu() { return ref<MenuSystem>(ref<addr>(kMenu)); }
    static bool is_native() { return ref<uint8_t>(0x523590) == 0xe9; }
    static void install() {
        install_all(port::toolkit_functions());
        install_all(port::screen_functions());
        install_all(port::start_functions());
        port::connect_screen();
        port::connect_start();
    }
    static inline Installed* native;
    static void prepare() {
        skip_test_sprite();
        replace(kPopup, [](guest::Call&) {}, 4);        // a menu of the original that is never shown; the native code has none
        replace(kPopupColours, [](guest::Call&) {}, 8);
        native = new Installed(install);
    }
    static CompareOptions statics() { return {.ignore = {{0x574314, 4}, {0x584178, 4}, {0x573ddc, 4}, {0x5841f4, 4}, {0x5841d8, 8}, {0x5841e8, 8}, {0x584508, 4}}}; }
    // The two sides draw on different surfaces, so only what they answer counts.
    static CompareOptions only_results() { return {.ignore = {{0x400000, 0x7fffffff}, {0x80000000, 0x7fffffff}}}; }
    static uint32_t picture() {
        Hash h;
        auto& c = *menu().context;
        h.add_bytes(ptr(c.pixels().value), 800 * 600 * 2);
        for (const int32_t v : {c.clip_left(), c.clip_top(), c.clip_right(), c.clip_bottom()}) h.add(uint32_t(v));
        return h.value();
    }
};
} // namespace

TEST_F(ScreenCompare, MessagesOfTheWindow) {
    on_guest([] {
        prepare();
        constexpr uint32_t kMessages[] = {0x100, 0x101, 0x102, 0x105, 0x200, 0x201, 0x202, 0x203, 0x204, 0x205, 0x206, 0x207, 0x208, 0x20a, 0x1c, 6, 7, 8, 0x86, 0x20, 0x400 - 1};
        for (const uint32_t message : kMessages) for (uint32_t first = 0; first < 256; first += 64)
            for (const int focus : {0, 1}) {
                const Comparison c = native->compare([=] {
                    ref<int32_t>(kFocus) = focus;
                    sim::gui::ports().receive_messages(&menu());
                    Hash h;
                    for (uint32_t k = first; k < first + 64; ++k) {
                        const uint32_t place = (k * 7) | (k * 5) << 16, wheel = k << 18 | (k & 3);
                        const uint32_t w = message == 0x20a ? wheel : message == 0x1c ? k & 1 : k;
                        if (is_native()) port::handle_window_message(message, w, place);
                        else call(0x525270, {ref<uint32_t>(kWindow), message, w, place});
                        h.add(uint32_t(menu().input_end));
                        h.add(uint32_t(ref<int32_t>(kFocus)));
                    }
                    return h.value();
                }, statics());
                EXPECT_TRUE(c) << std::hex << message << " " << first << " focus " << focus << ": " << c;
            }
        for (const uint32_t key : {uint32_t('X'), 0x73u, 0x12u, uint32_t('x'), uint32_t('A'), 0x0du}) {
            const Comparison c = native->compare([=] {
                sim::gui::ports().receive_messages(&menu());
                if (is_native()) port::handle_window_message(0x104, key, 1);
                else call(0x525270, {ref<uint32_t>(kWindow), 0x104, key, 1});
                return uint32_t(menu().input_end);
            }, statics());
            EXPECT_TRUE(c) << "Alt and " << key << ": " << c;
        }
    });
}
TEST_F(ScreenCompare, MenuSystemFromBeginningToEnd) {
    on_guest([] {
        prepare();
        CompareOptions o = statics();
        ignore_file_access(o);
        o.ignore.emplace_back(guest::to_guest(&menu().cursor_event), 4);        // the native code needs none
        o.ignore.emplace_back(guest::alloc(16), 0x200);                         // the native texts of the message box, which are made after this
        o.ignore.emplace_back(addr(guest::current()->teb) + 0x34, 4);                 // Windows' last error of the thread: the original asks for an event that exists already
        o.unset.emplace();
        // Deletes the old one first, which has the pages of the main menu open.
        const Comparison again = native->compare([] {
            sim::gui::ports().receive_messages(nullptr);
            call(0x4067d0);
            MenuSystem& m = menu();
            Hash h;
            for (const auto& t : {m.box.font, m.box.cancel, m.box.ok}) h.add_bytes(t.get(), std::strlen(t.get()) + 1);
            m.box.font = m.box.cancel = m.box.ok = {};      // the texts themselves are elsewhere
            return h.value();
        }, o);
        EXPECT_TRUE(again) << again;
        EXPECT_LT(again.unset_fields, 60u);
        const Comparison end = native->compare([] {
            ref<addr>(0x57ba0c) = 0;                        // the sounds have a test of their own; their device cannot be closed in a copy
            call(0x4055d0);
            return ref<uint32_t>(kMenu);
        }, [&] { CompareOptions all = o; all.ignore.emplace_back(0x10000000, 0x10000000); return all; }());
        EXPECT_TRUE(end) << end;
    });
}
TEST_F(ScreenCompare, PointerOfTheMouse) {
    on_guest([] {
        prepare();
        const auto run = [] {
            constexpr uint32_t kSetCursor = 0x55c230, kWindowThread = 0x57ba14, kHourglass = 0x7f02;
            ref<uint32_t>(kWindowThread) = sim::host().thread_id();     // from others the original asks the window's thread with a message
            Hash h;
            for (const uint32_t before : {0u, kHourglass}) for (const uint32_t shown : {1u, 0u, 1u}) {
                call(ref<addr>(kSetCursor), {before});
                thiscall(0x527d10, ref<addr>(kMenu), {shown});
                h.add(call(ref<addr>(kSetCursor), {before}));           // the one until now
            }
            return h.value();
        };
        const Comparison c = native->compare(run, statics());
        EXPECT_TRUE(c) << c;
        EXPECT_FALSE(native->compare_with_nothing(run, statics()));
    });
}
TEST_F(ScreenCompare, Pictures) {
    on_guest([] {
        prepare();
        for (const int focus : {0, 1}) for (const int active : {0, 1}) for (const int clears : {0, 1}) {
            const Comparison c = native->compare([=] {
                MenuSystem& m = menu();
                ref<int32_t>(kFocus) = focus;
                m.is_active = m.clears_screen = m.draws_all = 1;    // both begin with the same picture
                thiscall(0x5243c0, ref<addr>(kMenu));
                m.is_active = active;
                m.clears_screen = clears;
                m.draws_all = 1;
                m.changed.left = 5;
                Hash h;
                const auto state = [&] { for (const int32_t v : {m.is_active, m.draws_all, m.windows_changed, m.changed.left, int32_t(m.event_end)}) h.add(uint32_t(v)); if (focus) h.add(picture()); };
                h.add(thiscall(0x523e20, ref<addr>(kMenu)));
                thiscall(0x5243c0, ref<addr>(kMenu));
                state();
                for (const uint32_t now : {0u, 1u}) { thiscall(0x526e80, ref<addr>(kMenu), {now}); thiscall(0x5243c0, ref<addr>(kMenu)); state(); }
                return h.value();
            }, only_results());
            EXPECT_TRUE(c) << "focus " << focus << " active " << active << ": " << c;
        }
    });
}
