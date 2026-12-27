#pragma once
// Whether a button is pressed, and what a press does to it.
#include "sim/gui_menu.h"
#include "sim/gui_window.h"

namespace pc2::sim::gui {
enum class PressState : int32_t { Up, Down, UpHover, DownHover };
enum class PressMode : int32_t { Push = 0, Toggle = 1, Repeat = 3 };
inline bool is_down(PressState s) { return s == PressState::Down || s == PressState::DownHover; }
inline PressState with_hover(PressState s, bool hover) {
    return is_down(s) ? hover ? PressState::DownHover : PressState::Down : hover ? PressState::UpHover : PressState::Up;
}

// How buttons with pictures and buttons with texts behave under the mouse. B has state, state_before, mode and held, and kCanBeLocked.
template <class B> struct Pressing {
    B& b;
    uint32_t held() const { return uint32_t(b.held); }
    // While the button is held, leaving it lets it up and coming back presses it again. Before the press it may have been down: then
    // it is the other way round.
    uint32_t move() {
        if (b.hovered || (B::kCanBeLocked && b.locked)) return held();
        if (!b.held) b.state = with_hover(b.state, true);
        else {
            if (b.state == PressState::Up || b.state == PressState::Down) {
                b.state = b.state == PressState::Up ? PressState::DownHover : PressState::UpHover;
                b.play_sound(0);
            }
            if (B::kStopsWhenBack && b.mode == PressMode::Repeat) b.menu().stop_repeating();
            b.held = 1;
        }
        b.redraw();
        b.hovered = 1;
        return held();
    }
    uint32_t leave() {
        if (b.hovered && !(B::kCanBeLocked && b.locked)) {
            if (!b.held) b.state = with_hover(b.state, false);
            else {
                if (b.state == PressState::UpHover || b.state == PressState::DownHover) {
                    b.state = b.state == PressState::UpHover ? PressState::Down : PressState::Up;
                    b.play_sound(1);
                }
                if (b.mode == PressMode::Repeat) b.menu().stop_repeating();
            }
            b.redraw();
        }
        b.hovered = 0;
        return held();
    }
    uint32_t press() {
        if (B::kCanBeLocked && b.locked) return held();
        if (!is_down(b.state)) {
            b.state_before = PressState::Up;
            b.state = PressState::DownHover;
            if (b.mode == PressMode::Repeat) b.menu().start_repeating(*b.window, b);
        } else {
            b.state_before = PressState::Down;
            b.state = PressState::UpHover;
        }
        b.play_sound(0);
        if (!b.hovered) b.state = b.state == PressState::DownHover ? PressState::Up : b.state == PressState::UpHover ? PressState::Down : b.state;
        b.held = 1;
        b.redraw();
        return held();
    }
    uint32_t release(const Point* at) {
        if (!b.held) return 0;
        if (b.state == PressState::Up || b.state == PressState::Down) b.state = b.state_before; // the mouse is elsewhere
        else {
            if (b.mode == PressMode::Repeat) {
                b.state = b.state_before;
                b.menu().stop_repeating();
            } else if (B::is_toggle(b.mode)) {
                if (b.state == PressState::DownHover) b.window->pressed(b.id);
                b.notify(Note::Button, b.state == PressState::DownHover);
            } else {
                b.state = b.state_before;
                b.notify(Note::Button, 1);
            }
            b.play_sound(1);
        }
        b.held = 0;
        if (at) {
            Point p = *at;
            b.window->to_inside(p);
            b.hovered = b.contains(p.x, p.y);
            b.state = with_hover(b.state, b.hovered);
        }
        b.redraw();
        return held();
    }
    uint32_t cancel() {
        if (!b.held) return 0;
        b.state = b.state_before;
        b.held = 0;
        b.redraw();
        if (b.mode == PressMode::Repeat) b.menu().stop_repeating();
        return 0;
    }
    uint32_t click() {
        if (!b.visible) return 0;
        const int32_t hovered = b.hovered;
        b.hovered = 1;
        b.message(Message::LeftPress, 0, 0);
        b.message(Message::LeftRelease, 0, 0);
        b.hovered = hovered;
        return 1;
    }
};
} // namespace pc2::sim::gui
