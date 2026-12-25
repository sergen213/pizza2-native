#include "sim/gui_text_button.h"
#include <algorithm>
#include <cstring>
#include "sim/host.h"

namespace pc2::sim::gui {
void TextButton::create(int32_t new_id, int32_t new_x, int32_t new_y, const char* font_file, const char* new_text, const char* picture_file, bool toggles, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::TextButton);
    state = state_before = PressState::Up;
    held = 0;
    mode = toggles ? PressMode::Toggle : PressMode::Push;
    colour = 0xd0d0d0;
    hover_colour = 0xffffff;
    active_colour = 0xffff00;
    text = copy_text(new_text);
    width = height = reserved_3b4 = reserved_3b6 = 0;
    align = reserved_3bc = 0;
    font = menu().load_font(font_file);
    text_offset = 0;
    int32_t text_height = 16;
    if (font) {
        text_width = drawing().width(*font, text.get());
        text_height = font->line_height();
    } else text_width = int32_t(std::strlen(text.get())) * 12;
    for (auto& parts : pictures) for (PictureRef& p : parts) p.sprite = {};
    if (!picture_file) {
        width = int16_t(text_width);
        height = int16_t(text_height);
        set_size(text_width, text_height);
        return;
    }
    const PictureSeries series(picture_file);               // all left ends, then all middles, then all right ends
    for (int32_t s = 0; s < states(); ++s)
        for (int32_t part = 0; part < Parts; ++part) series.load(menu(), pictures[s][part], series.next + s + part * states(), true);
    const Size left = pictures[0][Left].sprite->canvas();
    text_x = left.width;
    text_y = (left.height - text_height) >> 1;
    lay_out();
    width = int16_t(area.right - area.left);
    height = int16_t(area.bottom - area.top);
}
void TextButton::destroy() {
    menu().release_font(font.get());
    for (auto& parts : pictures) for (PictureRef& p : parts) if (p.sprite) menu().release_picture(p.name);
    if (text) host().release(text.get());
    destroy_base();
}
void TextButton::lay_out() {
    Rect all{};                                             // without pictures; the original then takes what happens to lie on its stack
    for (int32_t i = 0; i < states(); ++i) {
        Sprite* const left = pictures[i][Left].sprite.get();
        if (!left) continue;
        const Size size = left->picture();
        const int32_t ends = size.width + pictures[i][Right].sprite->picture().width;
        const Point p = left->position();
        if (i == 0 && width > 0) text_width = width - ends;
        const Rect r{p.x, p.y, p.x + ends + text_width, p.y + size.height};
        all = i == 0 ? r : Rect{std::min(all.left, r.left), std::min(all.top, r.top), std::max(all.right, r.right), std::max(all.bottom, r.bottom)};
    }
    area.left = x + all.left;
    area.top = y + all.top;
    set_size(all.right - all.left, all.bottom - all.top);
}
void TextButton::set_text(const char* new_text) {
    if (std::strlen(new_text) == std::strlen(text.get())) std::strcpy(text.get(), new_text);
    else {
        host().release(text.get());
        text = copy_text(new_text);
    }
    lay_out();
    redraw();
}
void TextButton::draw_text(Context& to, int32_t text_left, int32_t text_top, Colour c) {
    drawing().set_position(*font, text_left, text_top, align);
    drawing().set_colour(*font, c);
    drawing().draw(*font, to, text.get());
}
void TextButton::draw(Context& to, int32_t dx, int32_t dy) {
    const int32_t left = x + dx, top = y + dy;
    const int32_t width_before = align == 2 ? 1 : align == 1 ? 2 : 0; // halves of the width that lie left of the text's position
    if (!pictures[0][Left].sprite) {
        if (font) draw_text(to, left + (width_before == 1 ? width / 2 : width_before == 2 ? width : 0), text_offset + top,
                            state == PressState::Up ? colour : is_down(state) ? active_colour : hover_colour);
        return;
    }
    const bool down = is_down(state);
    const auto& parts = pictures[state == PressState::DownHover && mode != PressMode::Toggle ? int32_t(PressState::Down) : int32_t(state)];
    drawing().draw(*parts[Left].sprite, to, left, top);
    int32_t at = left + parts[Left].sprite->canvas().width;
    const Size middle = parts[Middle].sprite->canvas();
    const int32_t room = width < 0 ? middle.width : text_width, end = at + room;
    const Rect clip = to.clip();
    drawing().set_clip(to, {std::max(clip.left, at), std::max(clip.top, top), std::min(clip.right, end), std::min(clip.bottom, top + middle.height)});
    for (int32_t left_over = room; left_over > 0; left_over -= middle.width, at += middle.width) drawing().draw(*parts[Middle].sprite, to, at, top);
    drawing().set_clip(to, clip);
    drawing().draw(*parts[Right].sprite, to, end, top);
    if (font) draw_text(to, left + text_x + down + (width_before == 1 ? text_width / 2 : width_before == 2 ? text_width : 0), top + text_y + text_offset + down,
                        state == PressState::Up ? colour : down ? active_colour : hover_colour);
}
uint32_t TextButton::message(Message m, int32_t value, uint32_t data) {
    Pressing<TextButton> pressing{*this};
    switch (m) {
    case Message::SetState:                                 // even under the mouse
        state = PressState(value);
        window->pressed(id);
        redraw();
        return 0;
    case Message::IsPressed: return is_down(state);
    case Message::SetMode: mode = PressMode(value); return 0;
    case Message::MouseMove: return pressing.move();
    case Message::MouseLeave: return pressing.leave();
    case Message::LeftPress: return pressing.press();
    case Message::LeftRelease: return pressing.release(pointer<Point>(data));
    case Message::RightPress: notify(Note::RightButtonDown, data); return 0;
    case Message::RightRelease: notify(Note::RightButtonUp, data); return 0;
    case Message::Cancel: return pressing.cancel();
    case Message::GetColour: case Message::ColourOf: return colour;
    case Message::SetColour: colour = Colour(value); return 0;
    case Message::SetText: if (std::strcmp(pointer<char>(data), text.get()) != 0) set_text(pointer<char>(data)); return 0;
    case Message::GetText: case Message::TextOf: return text.value;
    case Message::SetActiveColour: active_colour = Colour(value); return 0;
    case Message::GetActiveColour: case Message::ActiveColourOf: return active_colour;
    case Message::SetHoverColour: hover_colour = Colour(value); return 0;
    case Message::GetHoverColour: case Message::HoverColourOf: return hover_colour;
    case Message::GetFont: case Message::FontOf: return font.value;
    case Message::Click: return pressing.click();
    case Message::GetPictures: return address_of(pictures);
    case Message::HasFont: case Message::HasText: case Message::HasColour: case Message::HasActiveColour: case Message::HasHoverColour:
    case Message::HasWidth: case Message::HasAlign: case Message::HasTextOffset: return 1;
    case Message::WidthOf: return uint32_t(int32_t(width));
    case Message::AlignOf: return uint32_t(align);
    case Message::SetFormat: {
        const Format& f = *pointer<Format>(data);
        align = f.align;
        width = f.width;
        height = f.height;
        if (f.text_offset > Format::kKeepOffset) text_offset = f.text_offset;
        lay_out();
        redraw();
        return 0;
    }
    case Message::TextOffsetOf: return uint32_t(text_offset);
    case Message::SetTextOffset: text_offset = value; return 0;
    default: return 0;
    }
}
} // namespace pc2::sim::gui
