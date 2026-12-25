#pragma once
// The window system without a screen: every picture goes to memory, handlers only write down what they are told, and the time stands
// still between the steps. A script uses the original's addresses only, so both copies of the game run the same one.
#include <format>
#include <source_location>
#include <sys/mman.h>
#include "installed.h"
#include "port/port.h"
#include "port/toolkit.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"

namespace pc2::live {
namespace gui = sim::gui;
class Toolkit : public Compare {
protected:
    static constexpr int kWidth = 800, kHeight = 600;
    static inline guest::addr menu, buffer, context, recorder, end_recorder, timer_recorder;      // buffer: guest memory for arguments
    static inline uint32_t now;
    static inline Hash* log;
    static constexpr uint32_t kBuffer = 0x2000;

    static uint32_t call(guest::addr f, std::initializer_list<uint32_t> a) { return guest::thiscall(f, menu, a); }
    static guest::addr text(const char* s, uint32_t at = 0x400) { std::strcpy(guest::ptr<char>(buffer + at), s); return buffer + at; }
    static std::span<const uint16_t> pixels() { return {guest::ptr<uint16_t>(guest::ref<gui::Context>(context).pixels().value), size_t(kWidth * kHeight)}; }
    // Everything that is written down, so that a failure can say where the two began to differ.
    struct Records {
        static constexpr uint32_t kRoom = 1 << 20;
        struct Entry { uint32_t value, line; } entries[kRoom];
        uint32_t count;
    };
    static inline Records* records[2];                              // of the original, of the native code; seen by all copies
    static Records& mine() { return *records[guest::ref<uint8_t>(0x52a440) == 0xe9]; }
    static void record(uint32_t v, std::source_location from = std::source_location::current()) {
        if (!log) return;
        log->add(v);
        if (Records& r = mine(); r.count < Records::kRoom) r.entries[r.count++] = {v, from.line()};
    }
    static std::string first_difference() {
        const Records &a = *records[0], &b = *records[1];
        for (uint32_t i = 0; i < std::min(a.count, b.count); ++i)
            if (a.entries[i].value != b.entries[i].value || a.entries[i].line != b.entries[i].line)
                return std::format("\n  answer {} of {} and {}: original {:#x} in line {}, native {:#x} in line {}", i, a.count, b.count, a.entries[i].value, a.entries[i].line, b.entries[i].value, b.entries[i].line);
        std::string all = std::format("\n  {} and {} answers, the last ones of the original:", a.count, b.count);
        for (uint32_t i = a.count - std::min(a.count, 12u); i < a.count; ++i) all += std::format(" {}: {}", a.entries[i].line, int32_t(a.entries[i].value));
        return all;
    }
    template <int N> static void record_arguments(guest::Call& c) { for (int i = 0; i < N; ++i) record(c.args[i]); c.r.eax = 0; }
    template <int N> static guest::addr recorder_of() { return guest::make_thunk("recorder", record_arguments<N>, 0); } // for functions with N arguments

    // On a guest thread, before Installed.
    static void prepare() {
        using guest::ref;
        menu = ref<guest::addr>(0x57c5e0);
        for (Records*& r : records) r = static_cast<Records*>(mmap(nullptr, sizeof(Records), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0));
        buffer = guest::alloc(kBuffer);
        recorder = recorder_of<4>();                                // handlers of windows, and sound
        end_recorder = recorder_of<1>();
        timer_recorder = recorder_of<3>();
        const guest::addr picture = guest::call(0x54e221, {0x50});
        guest::thiscall(0x53c710, picture, {kWidth, kHeight, 0, 16, 0});
        context = guest::thiscall(0x539ea0, ref<guest::addr>(0x57c5c8));
        guest::thiscall(0x539280, context, {guest::thiscall(0x53d480, picture), kWidth, kHeight, kWidth * 2});
        guest::thiscall(0x539660, context, {0, 0, kWidth, kHeight});
        replace(0x5243c0, [](guest::Call& c) { guest::thiscall(0x523fe0, c.r.ecx, {context}); }, 0); // showing the screen
        replace(0x523e20, [](guest::Call& c) { c.r.eax = 1; }, 0);  // locking its surface, for which the copies have no thread
        // The program has hooks here that belong to the native game around it.
        constexpr uint8_t kProcess[] = {0x8b, 0x44, 0x24, 0x04, 0x56}, kSetMouse[] = {0x83, 0xec, 0x08, 0x8b, 0x44, 0x24, 0x0c};
        std::memcpy(guest::ptr(0x525fd0), kProcess, sizeof kProcess);
        std::memcpy(guest::ptr(0x527e20), kSetMouse, sizeof kSetMouse);
        skip_test_sprite();
    }
    // For Installed: everything in the table, also behind the hooks that prepare() has taken away.
    static void install_native() {
        port::install_toolkit();
        for (const port::Replacement& f : port::toolkit_functions()) {
            if (guest::ref<uint8_t>(f.function) != 0xe9) guest::hook(f.function, f.name, f.handler, f.arg_bytes, 5);
            EXPECT_EQ(guest::ref<uint8_t>(f.function), 0xe9) << f.name << " is not in place";
        }
    }
    // At the beginning of a script. The harness has just set its own clock.
    static void begin(Hash& h) {
        log = &h;
        mine().count = 0;
        now = 100'000'000;
        guest::ref<guest::addr>(0x55c294) = guest::stdcall_thunk<+[] { return now; }>("timeGetTime");
        guest::ref<guest::addr>(0x55c1fc) = guest::stdcall_thunk<+[](uint32_t x, uint32_t y) { record(x); record(y); return 1u; }>("SetCursorPos");
        guest::ref<uint32_t>(0x584504) = 0;                         // no focus: the cursor is not drawn between two pictures
        auto& m = guest::ref<gui::MenuSystem>(menu);
        m.handler = m.sound_function = recorder;
        m.input_first = m.input_end = 0;
        m.event_first = m.event_end = 0;
        for (int32_t i = 0; i < m.count; ++i) if (m.windows[i]) m.windows[i]->shown = 0;  // the main menu of the game: its buttons do real things
        step();                                                     // the first step begins the clock
    }
    static uint32_t step(uint32_t ms = 20) { now += ms; return call(0x525a10, {0}); }
    static void input(int32_t message, uint32_t first, uint32_t second = 0) { call(0x525fd0, {uint32_t(message), first, second}); }
    static void mouse(int32_t message, sim::Point p) { input(message, 0, uint32_t(uint16_t(p.x)) | uint32_t(uint16_t(p.y)) << 16); }
    static CompareOptions options() {
        CompareOptions o;
        o.ignore = {{0x574314, 4}, {0x584178, 4}, {0x573ddc, 4}, {0x5841f4, 4},  // static variables of functions; the native ones have their own
                    {0x5841d8, 8}, {0x5841e8, 8}, {0x584508, 4},                 // written, but never read
                    {0x585798, 8}};                                              // how often the lock of the lists was taken; native code needs fewer lists
        return o;
    }
};
} // namespace pc2::live
