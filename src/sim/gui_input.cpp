#include "sim/gui_input.h"
#include <cstring>
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"

namespace pc2::sim::gui {
bool Input::create(int32_t new_id, int32_t new_x, int32_t new_y, const char* font_file, const char* new_text, int32_t width, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::Input);
    allowed = Allowed::All;
    text = text_before = {};
    font = menu().load_font(font_file);
    if (!font) return false;
    set_size(width, font->line_height());
    colour = 0xa0a0a0;
    hover_colour = 0xa0a000;
    active_colour = 0xffffff;
    cursor_colour = 0xff0000;
    active = all_selected = 0;
    const auto width_of = [&](int32_t c) { return drawing().width(*font, uint8_t(c)); };
    text_width = width - width_of(' ');
    cursor_area.left = kCursorUnknown;
    int32_t narrowest = width_of(' ');
    for (int32_t c = '!'; c < 256; ++c) if (const int32_t n = width_of(c); n > 0 && n < narrowest) narrowest = n;
    if (!narrowest) narrowest = width_of('i');
    if (text_width < narrowest * 2) text_width = narrowest * 2;
    room = text_width / narrowest;
    text = static_cast<char*>(host().allocate(uint32_t(room + 1)));
    text_before = static_cast<char*>(host().allocate(uint32_t(room + 1)));
    erase_all();
    std::memset(text_before.get(), 0, size_t(room + 1));
    set_text(new_text);
    cursor = 0;
    inserts = 0;
    return true;
}
void Input::destroy() {                                     // the original does not give its font back
    menu().drop_keyboard(*this);
    host().release(text.get());
    host().release(text_before.get());
    destroy_base();
}
void Input::erase_all() { std::memset(text.get(), 0, size_t(room + 1)); }
void Input::set_text(const char* new_text) {
    std::strncpy(text.get(), new_text, size_t(room));
    text[room] = 0;
    int32_t width = drawing().width(*font, text.get());
    for (int32_t last = int32_t(std::strlen(text.get())) - 1; last >= 0 && width >= text_width; --last) {
        width -= drawing().width(*font, uint8_t(text[last]));
        text[last] = 0;
    }
    redraw();
}
void Input::draw(Context& to, int32_t dx, int32_t dy) {
    if (active && all_selected) {
        if (const int32_t width = drawing().width(*font, text.get()))
            drawing().fill(to, {area.left + dx, area.top + dy, width + area.left + dx, area.bottom + dy}, cursor_colour);
        else all_selected = 0;
    }
    drawing().set_position(*font, x + dx, y + dy, 0);
    drawing().set_colour(*font, active ? active_colour : hovered ? hover_colour : colour);
    drawing().draw(*font, to, text.get());
    if (active && !all_selected) {
        find_cursor(x + dx, y + dy);
        drawing().fill(to, cursor_area, cursor_colour);
    }
}
// A line before the character while it inserts, otherwise one below it.
void Input::find_cursor(int32_t left, int32_t top) {
    if (cursor_area.left != kCursorUnknown) return;
    for (int32_t i = 0; i < cursor; ++i) left += drawing().width(*font, uint8_t(text[i]));
    if (inserts) {
        cursor_area = {left - 1, top, left + 1, font->ascent() + top};
        return;
    }
    int32_t width = drawing().width(*font, uint8_t(text[cursor]));
    if (!width) width = drawing().first_width(*font);
    const int32_t below = font->ascent() + top;
    cursor_area = {left, below, left + width, below + 2};
}
void Input::set_cursor(const Point& mouse) {
    Point p = mouse;
    window->to_inside(p);
    int32_t left_over = p.x - x, i = 0;
    for (; text[i]; ++i) {
        left_over -= drawing().width(*font, uint8_t(text[i]));
        if (left_over < 0) break;
    }
    cursor = i;
    cursor_area.left = kCursorUnknown;
    redraw();
}
uint32_t Input::press(const Point& mouse) {
    const uint32_t since_last = ports().milliseconds() - g_last_press;
    g_last_press = ports().milliseconds();
    if (hovered && active) {
        menu().take_keyboard(*this);
        all_selected = since_last < kDoubleClickMs;
        set_cursor(mouse);
        return uint32_t(active);
    }
    all_selected = 0;
    if (!active) {
        menu().take_keyboard(*this);
        active = 1;
        std::strcpy(text_before.get(), text.get());
        set_cursor(mouse);
    } else {                                                // a click elsewhere ends the input
        menu().drop_keyboard(*this);
        active = 0;
        if (std::strcmp(text.get(), text_before.get()) != 0) notify(Note::Edit, text.value);
    }
    redraw();
    return 0;
}
uint32_t Input::finish_key(int32_t key) {
    menu().drop_keyboard(*this);
    if (key == kEscape) {
        erase_all();
        std::strcpy(text.get(), text_before.get());
        notify(Note::EditCancel, text.value);
    } else if (std::strcmp(text.get(), text_before.get()) != 0) notify(Note::Edit, text.value);
    active = 0;
    redraw();
    return 1;
}
bool Input::is_allowed(int32_t c) const {
    const bool digit = c >= '0' && c <= '9';
    switch (allowed) {
    case Allowed::All: break;
    case Allowed::SignedNumber: return c == '+' || c == '-' ? !cursor : digit;
    case Allowed::Digits: return digit;
    case Allowed::FileName: case Allowed::FileNameWithExtension: {
        const int32_t capital = c >= 'a' && c <= 'z' ? c - 32 : c;
        if (allowed == Allowed::FileName && c == '.') return false;
        return digit || (capital >= 'A' && capital <= 'Z') || c == ' ' || c == '_' || c == '.';
    }
    }
    return true;
}
bool Input::put(int32_t c) {
    int32_t width = drawing().width(*font, text.get());
    if (!is_allowed(c)) return false;
    if (all_selected) {
        erase_all();
        cursor = all_selected = 0;
        width = 0;
    }
    if (!inserts) width -= drawing().width(*font, uint8_t(text[cursor]));
    if (width + drawing().width(*font, uint8_t(c)) >= text_width) return false;
    if (std::strlen(text.get()) + 1 >= size_t(room)) return false;
    char* const at = text.get() + cursor;
    if (!inserts) *at = char(c);
    else if (const int32_t behind = room - cursor - 1; behind > 0) {
        std::memmove(at + 1, at, size_t(behind));
        *at = char(c);
    } else {
        cursor_area.left = kCursorUnknown;
        return true;
    }
    ++cursor;
    cursor_area.left = kCursorUnknown;
    return true;
}
void Input::edit(int32_t key) {
    if (all_selected) {
        if (key == kBackspace || key == kDelete) {
            erase_all();
            cursor = 0;
            cursor_area.left = kCursorUnknown;
        }
        if (key == kBackspace || key == kDelete || key == kHome || key == kLeft || key == kRight || key == kEnd) all_selected = 0;
    }
    switch (key) {
    case kBackspace:
        if (!cursor) return;
        if (room > cursor) std::memmove(&text[cursor - 1], &text[cursor], size_t(room - cursor));
        --cursor;
        break;
    case kHome: cursor = 0; break;
    case kLeft: if (cursor > 0) --cursor; break;
    case kRight: if (text[cursor]) ++cursor; break;
    case kEnd: cursor = int32_t(std::strlen(text.get())); break;
    case kInsert: inserts = !inserts; break;
    case kDelete:
        if (!text[cursor]) return;
        if (const int32_t behind = room - cursor - 1; behind > 0) std::memmove(&text[cursor], &text[cursor + 1], size_t(behind));
        break;
    default: return;
    }
    cursor_area.left = kCursorUnknown;
}
bool Input::type(int32_t key) {
    if (key >= ' ' && key < 256) {
        if (!put(key)) return false;
    } else edit(key);
    if (cursor_area.left == kCursorUnknown) redraw();
    return true;
}
uint32_t Input::message(Message m, int32_t value, uint32_t data) {
    switch (m) {
    case Message::MouseMove: hovered = 1; return 0;
    case Message::MouseLeave:
        if (hovered) {
            redraw();
            hovered = 0;
        }
        return 0;
    case Message::LeftPress: return press(*pointer<Point>(data));
    case Message::Cancel:
        if (active) {
            active = all_selected = 0;
            redraw();
            notify(Note::EditCancel, text.value);
        }
        return 0;
    case Message::Activate:
        hovered = active = all_selected = 1;
        cursor = 0;
        cursor_area.left = kCursorUnknown;
        redraw();
        menu().take_keyboard(*this);
        return 0;
    case Message::GetColour: case Message::ColourOf: return colour;
    case Message::SetColour: colour = Colour(value); return 0;
    case Message::SetText: set_text(pointer<char>(data)); return 0;
    case Message::GetText: case Message::TextOf: return text.value;
    case Message::SetActiveColour: active_colour = Colour(value); return 0;
    case Message::GetActiveColour: case Message::ActiveColourOf: return active_colour;
    case Message::SetHoverColour: hover_colour = Colour(value); return 0;
    case Message::GetHoverColour: case Message::HoverColourOf: return hover_colour;
    case Message::SetCursorColour: cursor_colour = Colour(value); return 0;
    case Message::GetCursorColour: case Message::CursorColourOf: return cursor_colour;
    case Message::SetAllowed: allowed = Allowed(value); return 0;
    case Message::GetAllowed: return uint32_t(allowed);
    case Message::Key:
        if (value == kEnter || value == kEscape) return finish_key(value);
        if (value == kTab) window->pressed(id);
        else type(value);
        return 1;
    case Message::HasFont: case Message::HasText: case Message::HasColour: case Message::HasActiveColour: case Message::HasHoverColour:
    case Message::HasCursorColour: case Message::HasWidth: return 1;
    case Message::FontOf: return font.value;
    case Message::WidthOf: return uint32_t(area.right - area.left);
    default: return 0;
    }
}
} // namespace pc2::sim::gui
