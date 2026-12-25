#pragma once
#include "compare.h"
#include "sim/gui_menu.h"
#include "sim/screen.h"
#include "sim/surface.h"

namespace pc2::live {
// The original locks a surface of DirectDraw to draw on the screen, native code draws in memory of the host. With this both sides draw in the same
// memory, and nobody shows it.
class MemoryScreen final : public sim::ScreenHost {
public:
    static constexpr int kWidth = 800, kHeight = 600;
    static constexpr guest::addr kFocus = 0x584504;
    // Before the copies are made. replace: Compare::replace.
    static MemoryScreen& use(void (*replace)(guest::addr, guest::Handler, uint32_t)) {
        static MemoryScreen screen;
        screen.memory_ = guest::alloc(kWidth * kHeight * 2);
        sim::set_screen_host(screen);
        replace(0x523e20, [](guest::Call& c) {
            c.r.eax = guest::ref<uint32_t>(kFocus);
            if (c.r.eax) guest::ref<sim::gui::MenuSystem>(c.r.ecx).context->draw_on_screen();
        }, 0);
        replace(0x538f60, [](guest::Call& c) { guest::ref<sim::Surface>(c.r.ecx).draw_on_screen(); c.r.eax = 1; }, 0);
        replace(0x539220, [](guest::Call&) {}, 0);          // gives the surface back
        replace(0x538da0, [](guest::Call&) {}, 24);         // shows a part of it
        replace(0x539860, [](guest::Call& c) { guest::ref<sim::Surface>(c.r.ecx).show_picture(); }, 0);
        return screen;
    }
    std::span<uint16_t> pixels() const { return {guest::ptr<uint16_t>(memory_), size_t(kWidth * kHeight)}; }
    Picture picture() override { return {pixels().data(), kWidth, kHeight, kWidth * 2}; }
    void show() override {}
    void show(const sim::Rect&) override {}
    void show_pointer(Pointer) override {}
private:
    guest::addr memory_ = 0;
};
} // namespace pc2::live
