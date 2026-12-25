#include "sim/gui_text.h"
#include <algorithm>
#include <cstring>
#include <span>
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"

namespace pc2::sim::gui {
bool Text::create(int32_t new_id, int32_t new_x, int32_t new_y, const char* font_file, const char* new_text, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::Text);
    text = {};
    room = first_line = 0;
    style = {};
    font = menu().load_font(font_file);
    if (!font) return false;
    colour = 0xffffff;
    width = 0;
    height = -1;
    align = TextAlign::Left;
    vertical = TextVertical::Top;
    set_text(new_text);
    lay_out();
    feels_mouse = 0;
    return true;
}
void Text::destroy() {
    if (style) for (Ptr<Font>& f : std::span(style->fonts).subspan(1)) {
        menu().release_font(f.get());
        f = {};
    }                                                       // the original forgets the memory of the style
    if (text) host().release(text.get());
    menu().release_font(font.get());
    destroy_base();
}
void Text::make_style() {
    if (style) return;
    auto* const s = static_cast<Style*>(host().allocate(sizeof(Style)));
    *s = {};
    s->indent = 20;
    s->bullet_radius = 2;
    style = s;
}
void Text::set_text(const char* new_text) {
    const auto length = int32_t(std::strlen(new_text));
    if (room < length) {
        if (text) host().release(text.get());
        text = {};
        room = 0;
    }
    has_marks = 0;
    if (style) for (Ptr<Font>& f : std::span(style->fonts).subspan(1)) {
        menu().release_font(f.get());
        f = {};
    }
    const auto capital = [](char c) { return c >= 'a' && c <= 'z' ? char(c - 32) : c; };
    for (const char* c = new_text; !has_marks && *c && (uint8_t(*c) <= ' ' || *c == '{'); ++c) // a text with marks begins with {HE
        has_marks = c[0] == '{' && capital(c[1]) == 'H' && capital(c[2]) == 'E';
    if (!text) {
        room = length;
        text = static_cast<char*>(host().allocate(uint32_t(length + 1)));
    }
    if (has_marks) {
        if (!style) {
            make_style();
            style->fonts[0] = font;
        }
        translate_marks(new_text);
    } else {
        std::strcpy(text.get(), new_text);
        std::replace(text.get(), text.get() + length, '\n', '\r');
    }
    lines = -1;
}
static bool ends_line(char c) { return c == '\n' || c == '\r'; }
void Text::lay_out() {
    if (has_marks) {
        lines = flow_marks(nullptr);
        return;
    }
    if (width && height) {
        drawing().wrap(*font, text.get(), width);
        lines = -1;
    }
    if (lines == -1) lines = 1 + int32_t(std::count_if(text.get(), text.get() + std::strlen(text.get()), ends_line));
    int32_t shown_width = width;
    if (width < 1) {
        shown_width = widest_line();
        area.left = align == TextAlign::Centre ? x - shown_width / 2 : align == TextAlign::Right ? x - shown_width : x;
    }
    set_size(shown_width, height < 1 ? font->line_height() : height);
}
int32_t Text::widest_line() {
    int32_t widest = 0;
    for (char* line = text.get(); *line;) {
        char* end = line;
        while (*end && !ends_line(*end)) ++end;
        const char mark = *end;
        *end = 0;
        widest = std::max(widest, drawing().width(*font, line));
        *end = mark;
        line = mark ? end + 1 : end;
    }
    return widest;
}
void Text::draw(Context& to, int32_t dx, int32_t dy) {
    const Rect clip = to.clip();
    drawing().set_clip(to, {std::max(clip.left, area.left + dx), std::max(clip.top, area.top + dy), std::min(clip.right, area.right + dx), std::min(clip.bottom, area.bottom + dy)});
    const int32_t left = x + dx, left_over = area.bottom - font->line_height() * lines - area.top;
    const int32_t top = y + dy + (vertical == TextVertical::Bottom ? left_over : vertical == TextVertical::Centre ? left_over / 2 : 0);
    drawing().set_colour(*font, colour);
    if (has_marks) {
        drawing().set_position(*font, left, top, int32_t(align));
        flow_marks(&to);
    } else {
        const char* first = text.get();
        for (int32_t skip = first_line; skip > 0; --skip) {
            const char* const end = std::strchr(first, '\n');
            if (!end) break;
            first = end + 1;
        }
        drawing().set_position(*font, align == TextAlign::Left ? left : align == TextAlign::Centre ? width / 2 + left : width + left, top, int32_t(align));
        drawing().draw(*font, to, first);
    }
    drawing().set_clip(to, clip);
}
void Text::change_layout() {
    redraw();
    lay_out();
    redraw();
}
uint32_t Text::message(Message m, int32_t value, uint32_t data) {
    switch (m) {
    case Message::LeftPress: return uint32_t(feels_mouse);
    case Message::LeftRelease: if (feels_mouse) notify(Note::Static); return 0;
    case Message::GetColour: case Message::ColourOf: return colour;
    case Message::SetColour:
        colour = Colour(value);
        redraw();
        return 0;
    case Message::SetText:
        if (std::strcmp(pointer<char>(data), text.get()) == 0) return 0;
        redraw();
        set_text(pointer<char>(data));
        lay_out();
        redraw();
        return 0;
    case Message::GetText: case Message::TextOf: return text.value;
    case Message::GetLines: return uint32_t(lines);
    case Message::GetHeight: case Message::HeightOf: return uint32_t(int32_t(height));
    case Message::GetFirstLine: return uint32_t(first_line);
    case Message::SetFirstLine:
        first_line = value;
        redraw();
        return 0;
    case Message::GetStyle:
        make_style();
        return style.value;
    case Message::SetVertical:
        vertical = TextVertical(value);
        change_layout();
        return 0;
    case Message::GetFont: case Message::FontOf: return font.value;
    case Message::HasFont: case Message::HasText: case Message::HasColour: case Message::HasWidth: case Message::HasAlign: case Message::HasVertical:
    case Message::HasHeight: return 1;
    case Message::WidthOf: return uint32_t(int32_t(width));
    case Message::AlignOf: return uint32_t(align);
    case Message::SetFormat: {
        const Format& f = *pointer<Format>(data);
        align = TextAlign(f.align);
        width = f.width;
        height = f.height;
        vertical = f.vertical < 2 || f.vertical > 4 || height < 1 ? TextVertical::Top : TextVertical(f.vertical);
        change_layout();
        return 0;
    }
    case Message::VerticalOf: return uint32_t(vertical);
    default: return 0;
    }
}
} // namespace pc2::sim::gui
