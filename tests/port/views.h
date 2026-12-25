#pragma once
// The windows of a running game, without a screen. A test opens a window and sends it everything that can happen in it:
//
//   TEST_F(ViewCompare, Message) {
//       start("third-quarter.piz");
//       same_events(sim::Window::Message, [] { method(0x482b70, 5, text("Title"), text("Text"), 0); });
//   }
//
// In both copies of the game the same calls go to the addresses of the original. Then all memory of the two is compared, and after
// every event the state of the window, so that a failure names the first event that did something else.
#include "installed_parts.h"
#include "port/start.h"
#include "port/views.h"
#include "port/windows.h"
#include "sim/lock.h"
#include "sim/timers.h"
#include "sim/archives.h"
#include "sim/gui_canvas.h"
#include "sim/gui_slider.h"
#include "sim/sound.h"
#include "sound_recorder.h"
#include "toolkit.h"
#include "win32/host.h"
#include "win32/internal.h"

namespace pc2::live {
class ViewCompare : public Toolkit {
protected:
    struct Event { int32_t id; gui::Note note; uint32_t value; };
    static inline std::optional<Installed> part;

    // A method of the game object. A text that is needed at the same time as another needs its own place.
    template <class... A> static uint32_t method(guest::addr f, A... a) { return guest::thiscall(f, guest::to_guest(&sim::game()), {uint32_t(a)...}); }
    static guest::addr words(const char* s) { return text(s, next_text_ += 0x100); }

    // Loads a game and takes away what the copies cannot have: a screen, sound, files, and threads that somebody waits for.
    void start(const char* save) {
        load(save);
        on_guest([] {
            const NoStep now;                               // nobody may be inside of a function while a jump is written over it
            prepare();
            original_engine();
            constexpr uint8_t kCanStand[] = {0x51, 0x53, 0x55, 0x8b, 0xe9};  // the game around it has a repair here
            std::memcpy(guest::ptr(0x489180), kCanStand, sizeof kCanStand);
            constexpr uint8_t kDrawMap[] = {0x8b, 0x44, 0x24, 0x04, 0x8b, 0x0d, 0x70, 0xc6, 0x57, 0x00};  // here it measures the time
            std::memcpy(guest::ptr(0x485120), kDrawMap, sizeof kDrawMap);
            constexpr uint8_t kNoMouse[] = {0x83, 0xc4, 0x10, 0x90, 0x90};   // while the map is dragged the host holds the pointer: these calls are left out
            for (const guest::addr set_mouse : {0x489616u, 0x489740u}) std::memcpy(guest::ptr(set_mouse), kNoMouse, sizeof kNoMouse);
            part.emplace([] {                               // the whole native game against the original
                port::install();
                sim::set_sound_ports(g_ports);              // sounds are only written down
                // Also behind the hooks that were taken away above.
                for (const std::span<const port::Replacement> functions : {port::toolkit_functions(), port::view_functions(), port::start_functions()}) for (const port::Replacement& f : functions)
                    if (!Installed::is_replaced(f.function)) guest::hook(f.function, f.name, f.handler, f.arg_bytes, 5);
            });
        });
    }
    // Runs it in both copies.
    static void same(const std::string& what, const std::function<void()>& script, CompareOptions o = {}) {
        const CompareOptions known = options();
        o.ignore.insert(o.ignore.end(), known.ignore.begin(), known.ignore.end());
        on_guest([&] {
            const auto run = [&] {
                Hash h;
                log = &h;
                mine().count = 0;
                next_text_ = 0x400;
                now = 100'000'000;
                g_record = {};
                win32::g_options.registry_file = "/nonexistent/none";   // both copies run at the same time; record_settings() sees what they write
                guest::ref<sim::Sound>(guest::ref<guest::addr>(0x57ba0c)).device() = original_engine();
                guest::ref<guest::addr>(0x55c294) = guest::stdcall_thunk<+[] { return now; }>("timeGetTime");
                guest::ref<guest::addr>(0x55c1fc) = guest::stdcall_thunk<+[](uint32_t x, uint32_t y) { record(x); record(y); return 1u; }>("SetCursorPos");
                for (const uint32_t flag : {0x24c, 0x250, 0x254}) sim::game().field<int32_t>(flag) = 0; // what other threads have begun
                script();
                record(g_record.hash.value());
                record_settings();
                record_locks();
                return h.value();
            };
            constexpr InnerFunction kPicture{0x531850, 0x10, 6}, kSetPicture{0x531910, 8, 7}, kAddSprite{0x5317b0, 0x14, 7}; // leave parts of what they make as they were
            o.ignore.insert(o.ignore.end(), {{0x568388, 4}, {0x57c694, 8}, {0x57c640, 8}});   // variables of functions; the native ones have their own
            // The map: the original counts how long its pictures take, and never tells anybody. What native code knows about a drag, and the time while
            // it moves the figures, is in variables of its own; MapPicture in compare_views.cpp sees in the pictures whether they are right.
            o.ignore.insert(o.ignore.end(), {{0x57c634, 1}, {0x57c654, 4}, {0x57c678, 4}, {0x57c620, 20}, {0x57c648, 12}, {0x57c690, 4}, {0x580a40, 8}, {0x580a5c, 4}});
            o.unset = {kPicture, kSetPicture, kAddSprite};
            o.ignore.emplace_back(0x57c6fc, 4);                     // a number that the original only keeps to sort the menu of a restaurant
            // Native code reads pictures in other portions, so it takes the locks of the archives and of their files another number of times.
            // That every lock was also left is in the record: record_locks().
            auto& archives = guest::ref<sim::Archives>(guest::ref<guest::addr>(0x57c5d8));
            o.ignore.emplace_back(guest::ref<guest::addr>(0x586c20), 0x480); // the C library's table of open files, with a lock for each
            o.ignore.emplace_back(guest::to_guest(archives.lock.section), uint32_t(sizeof archives.lock.section));
            for (int32_t i = 0; i < archives.count; ++i) if (archives.archives[i].is_file) o.ignore.emplace_back(lock_of_file(archives.archives[i].file), uint32_t(sizeof archives.lock.section));
            const sim::Locked timers(sim::game().timers().lock); // a copy has no timer thread that could leave it
            const Comparison c = part->compare(run, o);
            std::cout << what << ": " << c.unset_fields << " fields ignored\n";
            EXPECT_TRUE(c) << what << ": " << c << first_difference();
            EXPECT_GT(records[0]->count, 0u) << what << ": nothing was written down";
        });
    }
    // open: makes the window, or changes to its page. It is called again when an event has closed it. more: events that only this window knows.
    static void same_events(sim::Window kind, const std::function<void()>& open, const std::vector<Event>& more = {}, const CompareOptions& o = {}) {
        same(std::format("window {}", int(kind)), [&] {
            open();
            gui::Window* w = find(kind);
            record(w != nullptr);
            if (!w) return;
            std::vector<Event> events = every_event(*w);
            events.insert(events.end(), more.begin(), more.end());
            for (const Event& e : events) {
                if (!(w = find(kind))) {
                    open();
                    w = find(kind);
                }
                next_text_ = 0x400;
                record(uint32_t(e.id));
                record(uint32_t(e.note));
                guest::call(w->handler, {guest::to_guest(w), uint32_t(e.id), uint32_t(e.note), e.value});
                record_state(find(kind));
            }
        }, o);
    }
    static gui::Window* find(sim::Window kind) {
        const guest::addr handler = port::window_functions()[size_t(kind)].handler;
        auto& m = guest::ref<gui::MenuSystem>(menu);
        for (int32_t i = m.count - 1; i >= 0; --i) if (m.windows[i] && m.windows[i]->handler == handler) return m.windows[i].get();
        return nullptr;
    }
    // Every note for every element, with the values that such an element can send, and those of the window itself.
    static std::vector<Event> every_event(gui::Window& w) {
        std::vector<Event> all;
        for (int32_t i = 0; i < w.count; ++i) {
            gui::Element& e = *w.in_order[i].element;
            for (int32_t n = 0; n < int32_t(gui::Note::LastNormalMessage); ++n) {
                const auto note = gui::Note(n);
                if (note >= gui::Note::Slider && note <= gui::Note::SliderStart && e.kind == gui::Kind::Slider) {
                    const auto& s = static_cast<gui::Slider&>(e);
                    for (const int32_t v : {s.first, s.last, (s.first + s.last) / 2}) all.push_back({e.id, note, uint32_t(v)});
                } else for (const uint32_t v : {0u, 1u}) all.push_back({e.id, note, v});
            }
        }
        for (const gui::Note n : {gui::Note::WindowShow, gui::Note::WindowUpdate, gui::Note::WindowHide, gui::Note::Shutdown}) all.push_back({gui::Window::kNoElement, n, 0});
        return all;
    }
    static void record_state(gui::Window* w) {
        sim::Game& g = sim::game();
        const auto& m = guest::ref<gui::MenuSystem>(menu);
        for (const int32_t v : {int32_t(w != nullptr), w ? w->shown : 0, int32_t(m.event_end), int32_t(bool(g.dialog())), int32_t(bool(g.page())), g.dialog_position(), g.dialog_yes(), g.next_view(), g.page_state()}) record(uint32_t(v));
        record(g_record.hash.value());
        if (!w) return;
        Hash h;
        for (int32_t i = 0; i < w->count; ++i) h.add(uint32_t(w->in_order[i].element->visible));
        record(h.value());
    }
private:
    static void record_settings() {
        for (const char* const name : {"Options", "Sound"}) {
            std::array<uint8_t, 0x400> value{};
            record(uint32_t(win32::read_setting(name, value.data(), uint32_t(value.size()))));
            Hash h;
            h.add_bytes(value.data(), value.size());
            record(h.value());
        }
    }
    // A lock gives out numbers and serves them in order: when both counters are equal, nobody holds it.
    static void record_locks() {
        const auto is_free = [](const uint32_t* section) { return section[4] == section[5]; };
        auto& archives = guest::ref<sim::Archives>(guest::ref<guest::addr>(0x57c5d8));
        record(is_free(archives.lock.section));
        for (int32_t i = 0; i < archives.count; ++i) if (archives.archives[i].is_file) record(is_free(guest::ptr<uint32_t>(lock_of_file(archives.archives[i].file))));
    }
    // The C library has 20 files of its own, with locks in a table.
    static guest::addr lock_of_file(guest::addr file) {
        constexpr guest::addr kFiles = 0x576788, kLocks = 0x576e70;
        constexpr uint32_t kFileBytes = 0x20, kFirstLock = 0x1c;
        return guest::ref<guest::addr>(kLocks + 4 * (kFirstLock + (file - kFiles) / kFileBytes));
    }
    static inline uint32_t next_text_;
};
} // namespace pc2::live
