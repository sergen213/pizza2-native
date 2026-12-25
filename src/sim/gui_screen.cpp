// The window system's beginning and end, the screen, and what the system's window tells it. The original could also run in a window of
// Windows; here the host decides how the screen is shown, so there is only one way.
#include <algorithm>
#include <iterator>
#include "sim/gui_cursor.h"
#include "sim/gui_menu.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/picture.h"
#include "sim/screen.h"

namespace pc2::sim::gui {
// ---- beginning and end ---------------------------------------------------------------------------------------------
namespace {
constexpr Colour kWhite = 0xffffff, kGrey = 0xc0c0c0, kBlue = 0xff0000;
constexpr uint32_t kTooltipBytes = 0x50;                    // the original's objects are larger than what it uses of them
template <class T> T* allocate(uint32_t bytes = sizeof(T)) { return static_cast<T*>(host().allocate(bytes)); }
} // namespace

void MenuSystem::create(Surface& display, uint32_t new_window, Archives& files, Size screen) {
    Ports& p = ports();
    queue_lock.create();
    ticking.create();
    vtable = p.menu_vtable();
    clears_screen = 0;
    archives = &files;
    std::fill(std::begin(windows), std::end(windows), Ptr<Window>{});
    changed.left = kNoWhere;
    is_full_screen = 1;
    draws_at_once = 0;
    screen_image = {};
    screen_surface = 0;
    background = {};
    mouse_window = modal = {};
    mouse_element = keyboard = {};
    draws_all = changed_all = 1;
    count = 0;
    popup = {};                                             // the original loads its pictures, but never shows it
    mouse_x = mouse_y = 0;
    std::fill(std::begin(box_border), std::end(box_border), Ptr<Sprite>{});
    width = screen.width;
    height = screen.height;
    box_is_open = is_active = 0;
    box = {{}, kGrey, kWhite, kBlue, kWhite, {0, Window::kNoColour, Window::kNoColour, Window::kNoColour}, {}, {}}; // the texts come from the program
    input_first = input_end = event_first = event_end = 0;
    fonts = {};
    hover_window = hint_window = {};
    hover_element = hint_element = {};
    reserved_82cc = reserved_82d8 = 0;
    hint_time = 0;
    hint_x = 0;
    hint_y = 24;
    has_hints = 1;
    hint_delay = 500;
    pictures = {};
    picture_count = picture_room = 0;
    handler = sound_function = 0;
    thread = host().thread_id();
    cursor_sprite = {};
    reserved_8318 = tells_moves = 0;
    system_window = new_window;
    repeat_window = {};
    repeat_element = {};
    repeat_delay = 500;
    repeat_period = 50;
    repeat_left = right_is_down = left_is_down = 0;
    cursor_event = 0;
    has_image = 0;
    reserved_839c[0] = reserved_839c[3] = 0;
    reserved_839c[1] = reserved_839c[2] = uint32_t(Cursor::kKeep);
    reserved_83ac = 0;
    counts_per_second = p.counts_per_second();
    windows_changed = 0;
    next_number = 4000;
    reserved_83e4 = 0;

    p.receive_messages(this);
    context = display.new_child();
    lock = allocate<Lock>();
    lock->create("MenuCriticalSection");
    cursor = allocate<Cursor>();
    cursor->create(*this);
    is_active = 1;
    tooltip = allocate<Tooltip>(kTooltipBytes);
    tooltip->create(display, *this);
    load_box_border("REQUEST_OUTL");
}
void MenuSystem::destroy() {
    Ports& p = ports();
    vtable = p.menu_vtable();
    set_active(false);
    if (system_window) p.receive_messages(nullptr);
    drop_cursor();
    for (int32_t i = 0; i < count; ++i) {
        delete_window(windows[i].get());
        windows[i] = {};
    }
    drop_unused_pictures();
    if (box_is_open) {                                      // by another thread
        box_is_answered = 1;
        while (box_is_open) p.nap();
    }
    drop_background();
    cursor->destroy();
    host().release(cursor.get());
    delete_picture(screen_image.get());
    lock->destroy();
    host().release(lock.get());
    tooltip->destroy();
    host().release(tooltip.get());
    for (const Ptr<Sprite>& s : box_border) delete_sprite(s.get());
    host().release(pictures.get());                         // those that somebody still uses stay behind
    delete_surface(context.get());
    drop_fonts();
    ticking.destroy();
    queue_lock.destroy();
}

// ---- the screen ------------------------------------------------------------------------------------------------------
bool MenuSystem::begin_picture() {
    if (!ports().has_focus()) return false;
    context->draw_on_screen();
    return true;
}
void MenuSystem::present() {
    if (ports().is_ending()) return;
    drawn = {};
    const Locked all(*lock);
    if (!is_active || !begin_picture()) return;
    if (clears_screen) context->clear();
    draw(*context);
    if (windows_changed) {
        tell_game(Note::WindowUpdate, 0);
        windows_changed = 0;
    }
    if (ports().has_focus()) context->show();
    draws_all = 0;
}
void MenuSystem::move_cursor(Point mouse) {
    const Locked all(*lock);
    context->draw_on_screen();
    Rect changed_here;
    if (ports().draw_cursor(*cursor, *context, mouse, changed_here))
        context->show_part(changed_here.left, changed_here.top, changed_here.right - changed_here.left, changed_here.bottom - changed_here.top);
}
void MenuSystem::set_active(bool now) {
    if (ports().is_ending()) return;
    const Locked all(*lock);
    is_active = now;
    if (now) changed_whole();
}
void MenuSystem::show_pointer(bool shown) { screen_host().show_pointer(shown ? ScreenHost::Pointer::Arrow : ScreenHost::Pointer::None); }

// ---- messages of the system ------------------------------------------------------------------------------------------------
namespace {
// Keys that do not write a character get numbers of the window system's own. Others arrive as characters.
int32_t number_of_key(uint32_t system_key) {
    struct Key { uint8_t system; int16_t number; };
    constexpr Key kKeys[] = {
        {0x08, 0x12c}, {0x24, 0x12e}, {0x26, 0x12f}, {0x21, 0x130}, {0x25, 0x131}, {0x65, 0x132}, {0x27, 0x133}, {0x23, 0x134}, // backspace, home, up, page up, left, 5, right, end
        {0x28, 0x135}, {0x22, 0x136}, {0x2d, 0x137}, {0x2e, 0x138},                                                             // down, page down, insert, delete
        {0x70, 0x139}, {0x71, 0x13a}, {0x72, 0x13b}, {0x73, 0x13c}, {0x74, 0x13d}, {0x75, 0x13e}, {0x76, 0x13f}, {0x77, 0x140}, {0x78, 0x141}, {0x79, 0x142}, {0x7a, 0x143}, {0x7b, 0x144}, // F1 to F12
        {0x13, 0x191}, {0x2f, 0x190}};                                                                                          // pause, help
    const Key* const k = std::ranges::find(kKeys, system_key, &Key::system);
    return k == std::end(kKeys) ? 0 : k->number;
}
} // namespace
void MenuSystem::receive(const InputMessage& m) {
    constexpr uint32_t kF4 = 0x73;
    switch (m.message) {
    case InputMessage::kDestroy: case InputMessage::kClose:
        set_active(false);
        ports().receive_messages(nullptr);
        system_window = 0;
        ports().end_program();
        break;
    case InputMessage::kFocus:
        ports().has_focus() = int32_t(m.first);
        if (m.first == 1) changed_whole();
        break;
    case InputMessage::kKeyDown:
        if (const int32_t key = number_of_key(m.first)) add_input(true, {m.message, uint32_t(key), 0});
        break;
    case InputMessage::kSystemKeyDown:                      // with Alt
        if (m.first == 'X' || m.first == kF4) add_input(true, m);
        break;
    case InputMessage::kMouseMove: case InputMessage::kLeftDown: case InputMessage::kRightDown: add_input(false, m); break;
    case InputMessage::kCharacter: case InputMessage::kLeftUp: case InputMessage::kRightUp: case InputMessage::kWheel: add_input(true, m); break;
    default: break;
    }
}
} // namespace pc2::sim::gui
