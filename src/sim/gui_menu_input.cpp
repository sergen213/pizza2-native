// Input, the messages to the windows' handlers, and what happens again and again.
#include <algorithm>
#include "sim/gui_cursor.h"
#include "sim/gui_menu.h"
#include "sim/gui_tooltip.h"
#include "sim/gui_window.h"
#include "sim/host.h"

namespace pc2::sim::gui {
static int32_t next(int32_t place) { return (place + 1) & (MenuSystem::kQueue - 1); }

// ---- from the system ------------------------------------------------------------------------------------------------
// Only moves of the mouse replace a waiting one. The original also did that with presses of buttons, and lost them.
void MenuSystem::add_input(const InputMessage& m) {
    const bool is_move = m.message == InputMessage::kMouseMove;
    if (is_move && is_active && ports().has_focus() && cursor->is_shown) move_cursor({int32_t(m.second & 0xffff), int32_t(m.second >> 16)});
    if (is_move && input_first != input_end)
        for (int32_t i = next(input_first); i != input_end; i = next(i))
            if (input[i].message == m.message) {
                input[i] = m;
                return;
            }
    if (next(input_end) == input_first) return;             // full
    // A button that goes up without having gone down belongs to someone else.
    switch (m.message) {
    case InputMessage::kLeftDown: left_is_down = 1; break;
    case InputMessage::kRightDown: right_is_down = 1; break;
    case InputMessage::kLeftUp:
        if (!left_is_down) return;
        left_is_down = 0;
        break;
    case InputMessage::kRightUp:
        if (!right_is_down) return;
        right_is_down = 0;
        break;
    default: break;
    }
    input[input_end] = m;
    input_end = next(input_end);
}
void MenuSystem::drop_input(bool keys, bool mouse_too) {
    if (!(keys || mouse_too) || input_first == input_end) return;
    for (int32_t i = next(input_first); i != input_end; i = next(i)) {
        const int32_t m = input[i].message;
        const bool is_key = m == InputMessage::kKeyDown || m == InputMessage::kCharacter || m == InputMessage::kSystemKeyDown;
        const bool is_mouse = m == InputMessage::kLeftDown || m == InputMessage::kLeftUp || m == InputMessage::kRightDown || m == InputMessage::kRightUp
            || m == InputMessage::kWheel;
        if ((keys && is_key) || (mouse_too && is_mouse)) input[i].message = InputMessage::kNothing;
    }
}
void MenuSystem::process(const InputMessage& m) {
    switch (m.message) {
    case InputMessage::kRemoveElement: pointer<Window>(m.first)->remove(int32_t(m.second)); break;
    case InputMessage::kKeyDown: case InputMessage::kCharacter: press_key(int32_t(m.first)); break;
    case InputMessage::kSystemKeyDown:
        if (m.first == 'X' || m.first == 's') {
            if (handler) post(handler, 0, address_of(this), Note::Shutdown, m.first);
            else ports().end_program();
        }
        break;
    case InputMessage::kMouseMove: case InputMessage::kLeftDown: case InputMessage::kLeftUp: case InputMessage::kRightDown: case InputMessage::kRightUp:
        mouse(m.message, int32_t(m.second & 0xffff), int32_t(m.second >> 16), m.first);
        break;
    case InputMessage::kWheel: turn_wheel(m.first, m.second); break;
    default: break;
    }
}

// ---- keys --------------------------------------------------------------------------------------------------------------------
void MenuSystem::press_key(int32_t key) {
    if (keyboard && keyboard->message(Message::Key, key)) return;
    for (int32_t i = count - 1; i >= 0; --i) if (windows[i] && windows[i]->press_hotkey(key)) return; // also in hidden windows
    if (handler) post(handler, 0, address_of(this), Note::Key, uint32_t(key));
}
void MenuSystem::take_keyboard(Element& e) {
    if (keyboard.get() == &e) return;
    if (keyboard) keyboard->message(Message::Cancel);
    keyboard = &e;
}
void MenuSystem::give_keyboard(Window& w, int32_t id) {
    if (!w.shown || (modal && modal.get() != &w)) return;
    hide_hint();
    Element* const e = w.find(id);
    if (mouse_element && mouse_element.get() != e) {
        mouse_element->message(Message::Cancel);
        mouse_window = {};
        mouse_element = {};
    }
    hover_element = e;
    hover_window = &w;
    const bool holds_mouse = e->message(Message::Activate);
    mouse_window = holds_mouse ? hover_window : nullptr;
    mouse_element = holds_mouse ? hover_element : nullptr;
}

// ---- the mouse ----------------------------------------------------------------------------------------------------------------
void MenuSystem::turn_wheel(uint32_t first, uint32_t second) {
    if (mouse_element) return;
    const Point at = ports().to_window(*this, {int16_t(second), int16_t(second >> 16)});
    Element* nearest = nullptr;
    int32_t least = 0;
    for (int32_t i = count - 1; i >= 0; --i) {
        Window* const w = windows[i].get();
        if (!w || !w->shown || (modal && modal.get() != w)) continue;
        int32_t distance;
        Element* const slider = w->nearest_slider(at, distance);
        if (!slider || (nearest && distance >= least)) continue;
        nearest = slider;
        least = distance;
    }
    if (nearest) nearest->message(Message::Step, int16_t(first >> 16) > 0);
}
void MenuSystem::mouse_is_here() { mouse(InputMessage::kMouseMove, mouse_x, mouse_y, 0); }
void MenuSystem::set_mouse(int32_t x, int32_t y, bool drops_moves, bool tells) {
    mouse_x = x;
    mouse_y = y;
    ports().put_mouse(*this, {x, y});
    if (drops_moves) for (int32_t i = input_first; i != input_end; i = next(i)) if (input[i].message == InputMessage::kMouseMove)
        input[i].message = InputMessage::kNothing;
    if (tells) mouse_is_here();
}
void MenuSystem::end_hover() {
    if (!hover_element || !hover_window) return;
    hover_element->message(Message::MouseLeave, 0, address_of(&ports().mouse()));
    hover_element = {};
}
// The element that holds the mouse gets everything. Returns whether that is all.
bool MenuSystem::give_to_holder(Message m) {
    Mouse& now = ports().mouse();
    bool is_covered = false;
    for (int32_t i = count - 1; i >= 0 && windows[i] != mouse_window; --i) {
        const Window* const w = windows[i].get();
        if (!w || !w->shown || !w->contains(now.at)) continue;
        w->element_at(now.at, is_covered);
        if (is_covered) break;
    }
    now.is_held = 1;
    const bool is_on = !is_covered && mouse_window->is_on(now.at, mouse_element.get());
    if (mouse_element->message(m == Message::MouseMove && !is_on ? Message::MouseLeave : m, 0, address_of(&now))) return true;
    mouse_window = {};
    mouse_element = {};
    return m == Message::LeftRelease || m == Message::RightRelease;
}
// Returns whether the mouse is on this window. held: what the element answered, if there is one.
bool MenuSystem::give_to_window(Message message, Window& w, uint32_t& held) {
    const Mouse& now = ports().mouse();
    if (!w.shown || !w.contains(now.at)) return false;
    if (modal && modal.get() != &w) {
        hover_element = {};
        return true;
    }
    bool on_window;
    Element* const e = w.element_at(now.at, on_window);
    if (e) {
        if (hint_element.get() != e) {
            hint_window = &w;
            hint_element = e;
            hint_was_shown = 0;
            hint_time = ports().milliseconds() + uint32_t(hint_delay);
            if (e->reports_hover) w.notify(e->id, Note::Hover, e->help.value);
            if (!has_hints) hint_was_shown = 1;
        }
        held = e->locked ? 0 : e->message(message, 0, address_of(&now));
        hover_element = e;
        return true;
    }
    if (hint_element) {
        hide_hint();
        end_hint();
        hint_element = {};
    }
    hover_element = {};
    if (!on_window) return false;                           // it can be seen through here
    if (message == Message::LeftRelease || message == Message::RightRelease) {
        ports().window_click() = now.at;
        w.notify(Window::kNoElement, message == Message::LeftRelease ? Note::LeftClick : Note::RightClick, address_of(&ports().window_click()));
    }
    return true;
}
void MenuSystem::mouse(int32_t message, int32_t x, int32_t y, uint32_t keys) {
    Mouse& now = ports().mouse();
    now = {{x, y}, {x - mouse_x, y - mouse_y}, keys, 0};
    mouse_x = x;
    mouse_y = y;
    const auto tell_handler = [&](Note note) {
        if (!handler) return;
        ports().game_click() = {x, y};
        post(handler, 0, address_of(this), note, address_of(&ports().game_click()));
    };
    Message next;
    Note note{};
    switch (message) {
    case InputMessage::kMouseMove:
        next = Message::MouseMove;
        if (tells_moves) {
            ports().game_click() = {x, y};
            post(handler, 0, address_of(this), Note::MouseMove, address_of(&ports().game_click()));
        }
        if (hint_element) {
            hint_time = ports().milliseconds() + uint32_t(hint_delay);
            if (!hint_window->is_on_for_hint(now.at, hint_element.get())) {
                end_hint();
                hint_element = {};
                hide_hint();
            }
        }
        break;
    case InputMessage::kLeftDown: next = Message::LeftPress; note = Note::LeftButtonDown; break;
    case InputMessage::kLeftUp: next = Message::LeftRelease; note = Note::LeftButtonUp; break;
    case InputMessage::kRightDown: next = Message::RightPress; note = Note::RightButtonDown; break;
    case InputMessage::kRightUp: next = Message::RightRelease; note = Note::RightButtonUp; break;
    default: return;
    }
    if (next != Message::MouseMove) hide_hint();
    uint32_t held = keys;                                   // the original's: only an element's answer should count
    if (mouse_element) {
        if (give_to_holder(next)) return;
        held = 0;
    }
    if (next == Message::MouseMove) {
        // Is the last element still under the mouse? Another window, even a hidden one, may lie on its window.
        int32_t i = count - 1;
        while (i >= 0 && !(windows[i] && (windows[i] == hover_window || windows[i]->contains(now.at)))) --i;
        const bool can_be_there = i < 0 || windows[i] == hover_window;
        if (can_be_there && hover_element && hover_window && hover_window->is_on(now.at, hover_element.get())) return;
        end_hover();
    }
    for (int32_t i = count - 1; i >= 0; --i) {
        if (!windows[i] || !give_to_window(next, *windows[i], held)) continue;
        if (hover_element) {
            hover_window = windows[i];
            mouse_window = held ? hover_window : nullptr;
            mouse_element = held ? hover_element : nullptr;
        }
        break;
    }
    if (next != Message::MouseMove) tell_handler(note);
    else if (handler) ports().game_click() = {x, y};
}
void MenuSystem::start_repeating(Window& w, Element& e) {
    repeat_window = &w;
    repeat_left = repeat_delay;
    repeat_element = &e;
    e.message(Message::Repeat);
}
void MenuSystem::stop_repeating() {
    repeat_window = {};
    repeat_element = {};
    repeat_left = 0;
}
void MenuSystem::play_sound(Window& w, int32_t id, Kind kind, uint32_t moment) {
    if (sound_function) ports().call(sound_function, {address_of(&w), uint32_t(id), uint32_t(kind), moment});
}

// ---- messages to handlers -----------------------------------------------------------------------------------------------------
void MenuSystem::post(uint32_t to, uint32_t window, int32_t id, Note note, uint32_t value) {
    const Locked queue(queue_lock);
    if (next(event_end) == event_first) return;             // full
    const Event e{to, window, id, note, value};
    if (int32_t(note) > int32_t(Note::User) || int32_t(note) < 0) // the game's own messages wait only once
        for (int32_t i = event_first; i != event_end; i = next(i))
            if (const Event& o = events[i]; o.note == note && o.handler == to && o.window == window && o.id == id && o.value == value) return;
    events[event_end] = e;
    event_end = next(event_end);
}
bool MenuSystem::tell_game(Note note, uint32_t value) {
    if (!handler) return false;
    post(handler, 0, 0, note, value);
    return true;
}
constexpr Note kDropped = Note::User;
void MenuSystem::deliver() {
    while (event_first != event_end) {                      // a handler may add more, or deliver the rest itself
        const Event e = events[event_first];
        event_first = next(event_first);
        // Another thread can post one just after the window was closed and its events were dropped. The original then works with a deleted window.
        if (e.window && !has(from_address<const Window>(e.window))) continue;
        if (e.note == kDropped || (e.window && ports().is_too_late(*from_address<Window>(e.window), e.id, e.note))) continue;
        ports().call(e.handler, {e.window, uint32_t(e.id), uint32_t(e.note), e.value});
    }
}
void MenuSystem::drop_events_of(const Window* w) {
    for (int32_t i = event_first; i != event_end; i = next(i)) if (events[i].window == address_of(w)) events[i].note = kDropped;
}
void MenuSystem::drop_events() {
    const Locked queue(queue_lock);
    event_first = event_end;
}

// ---- again and again ------------------------------------------------------------------------------------------------------------
void MenuSystem::tick() {
    const int32_t elements = ticking.entries;               // those that are added now wait
    const uint32_t now = ports().milliseconds();
    uint32_t elapsed = g_has_ticked ? now - g_last_tick : 0;
    constexpr uint32_t kLongestGapMs = 10'000;
    if (elapsed > kLongestGapMs) elapsed = 0;
    g_has_ticked = true;
    g_last_tick = now;
    for (int32_t i = 0; i < elements; ++i) if (auto* const e = pointer<Element>(ticking.at(i))) e->tick(elapsed);
    if (repeat_element) {
        repeat_left -= int32_t(elapsed);
        if (repeat_left < 1) {
            repeat_left += repeat_period;
            repeat_element->message(Message::Repeat);
        }
    }
    for (int32_t i = 0; i < count; ++i) if (windows[i]) windows[i]->tick(elapsed);
}
int32_t MenuSystem::run_once(bool measures) {
    thread = host().thread_id();
    tick();
    const int64_t begin = measures ? ports().counter() : 0;
    if (input_first != input_end) {
        const InputMessage m = input[input_first];
        input_first = next(input_first);
        ports().process(*this, m);
        if (draws_at_once) {
            ports().draw_if_changed(*this);
            draws_at_once = 0;
        }
    }
    deliver();
    ports().draw_if_changed(*this);
    if (!measures || !counts_per_second) return 0;
    return int32_t(int64_t(double(ports().counter() - begin) * 1000 / double(counts_per_second)));
}
} // namespace pc2::sim::gui
