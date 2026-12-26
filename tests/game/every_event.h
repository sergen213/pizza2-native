#pragma once
#include <cstdint>
#include <vector>
#include "sim/gui_slider.h"
#include "sim/gui_window.h"

namespace pc2::live {
struct WindowNote { int32_t id; sim::gui::Note note; uint32_t value; };
// Every note for every element, with the values that such an element can send, and those of the window itself.
inline std::vector<WindowNote> every_event(sim::gui::Window& w) {
    namespace gui = sim::gui;
    std::vector<WindowNote> all;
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
} // namespace pc2::live
