// The box that is shown while the game loads, and short notes.
#include "sim/boxes.h"
#include "sim/gui_menu.h"
#include "sim/gui_ports.h"
#include "sim/gui_window.h"
#include "sim/window.h"

namespace pc2::sim {
namespace {
BoxPorts* g_ports;
gui::Window& open_box(Window kind) {
    uint32_t number = 0;
    gui::Window& box = *g_ports->open(kind, number);
    g_ports->box() = &box;
    return box;
}
void show_alone(gui::Window& box) {                     // no other window gets input
    gui::MenuSystem& menu = g_ports->menu();
    menu.show(box.number);
    menu.modal = &box;
}
} // namespace
void set_box_ports(BoxPorts& p) { g_ports = &p; }

void show_loading_box(bool greys_picture) {
    gui::MenuSystem& menu = g_ports->menu();
    if (greys_picture) menu.set_background(&grey_copy_of_screen(menu));
    show_alone(open_box(Window::PleaseWait));
    menu.run_once(false);
}
void hide_loading_box() {
    gui::MenuSystem& menu = g_ports->menu();
    menu.set_background(nullptr);
    menu.modal = nullptr;
    menu.close(g_ports->box().get());
}
void show_note(const char* button, const char* text) {
    constexpr int32_t kText = 1001, kButton = 1016, kYes = 1017, kNo = 1018, kPauseMs = 10;
    gui::MenuSystem& menu = g_ports->menu();
    gui::Window& box = open_box(Window::PleaseWaitWithProgress);
    box.tell(kButton, gui::Kind::TextButton, gui::Message::SetText, 0, gui::ports().share_text(button));
    box.tell(kText, gui::Kind::Text, gui::Message::SetText, 0, gui::ports().share_text(text));
    box.hide_now(kYes);
    box.hide_now(kNo);
    g_ports->note_was_read() = 0;
    show_alone(box);
    while (!g_ports->note_was_read() && !gui::ports().is_ending()) {
        menu.run_once(false);
        gui::ports().wait_for_input(kPauseMs);
    }
    menu.modal = nullptr;
    menu.close(&box);
    g_ports->box() = nullptr;
}
} // namespace pc2::sim
