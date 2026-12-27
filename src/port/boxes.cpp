// The boxes that lie over everything else.
#include "port/boxes.h"
#include "port/guest_io.h"
#include "port/port.h"
#include "port/windows.h"
#include "sim/boxes.h"
#include "sim/gui_menu.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kMenu = 0x57c5e0, kBox = 0x57c5f4, kNoteWasRead = 0x57de70, kFormat = 0x54f084;
struct Boxes final : sim::BoxPorts {
    sim::gui::MenuSystem& menu() override { return ref<sim::gui::MenuSystem>(ref<addr>(kMenu)); }
    sim::gui::Window* open(sim::Window w, uint32_t& number) override { return ptr<sim::gui::Window>(build_window(w, number)); }
    sim::Ptr<sim::gui::Window>& box() override { return ref<sim::Ptr<sim::gui::Window>>(kBox); }
    int32_t& note_was_read() override { return ref<int32_t>(kNoteWasRead); }
} g_boxes;

void show_note(Call& c) {
    constexpr uint32_t kLongest = 4096;
    const StackMemory text(kLongest);
    call(kFormat, {text.at(), c.args[1], to_guest(c.args + 2)});
    sim::show_note(ptr<char>(c.args[0]), ptr<char>(text.at()));
}
constexpr Replacement kFunctions[] = {
    {0x406910, "show loading box", {0x6a, 0xff, 0x68, 0x3b, 0x7d}, [](Call& c) { sim::show_loading_box(c.args[0]); }, 0, true},
    {0x406a60, "hide loading box", {0x8b, 0x0d, 0xe0, 0xc5, 0x57}, [](Call&) { sim::hide_loading_box(); }, 0, true},
    {0x406d70, "show note",        {0xb8, 0x04, 0x10, 0x00, 0x00}, show_note, 0, true},
};
} // namespace
std::span<const Replacement> boxes_functions() { return kFunctions; }
void connect_boxes() {
    sim::set_box_ports(g_boxes);
}
void install_boxes() { install(kFunctions); }
} // namespace pc2::port
