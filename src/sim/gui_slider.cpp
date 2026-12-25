#include "sim/gui_slider.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include "sim/gui_colour.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"

namespace pc2::sim::gui {
constexpr int32_t kNoColour = 999'999;                      // no pixel of the bar can be coloured
void Slider::create(int32_t new_id, int32_t new_style, int32_t new_x, int32_t new_y, int32_t new_length, const char* file, bool is_vertical, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::Slider);
    for (PictureRef& p : bar_pictures) p.sprite = {};
    for (PictureRef& p : track_pictures) p.sprite = {};
    for (auto& looks : thumbs) for (PictureRef& p : looks) p.sprite = {};
    bar = {};
    vertical = is_vertical;
    held_thumb = hovered_thumb = 0;
    style = new_style;
    text = {};
    text_format = {};
    colour_start = follows = whole = reversed = 0;
    step = -1;

    PictureSeries series(file, PictureSeries::Digits::Two);
    int32_t shortest = 0, across = 0;
    for (PictureRef& p : track_pictures) {
        series.load(menu(), p);
        const Size s = cross_and_length(p.sprite->picture());
        shortest += s.height;
        across = std::max(across, s.width);
    }
    length = std::max(new_length, shortest);
    for (PictureRef& p : bar_pictures) series.load(menu(), p);
    if (!style) for (int i = 0; i < 3; ++i) series.load(menu(), thumbs[0][i], i < 2);
    track_x = track_y = kNoWhere;
    offset_x = offset_y = 0;
    bar_length = length;
    first = lowest = 0;
    last = highest = 100;
    set_value(0, 0);
    set_value(0, 1);

    const Size size = vertical ? Size{across, length} : Size{length, across};
    bar = drawing().new_sprite(size.width, size.height, drawing().pixel(drawing().screen(), 0xff00), true);
    colours[0] = 0x00ffff;
    colours[1] = 0xffffff;
    colours[2] = 0xff0000;
    ports().bake(*this);                        // by address: src/mirror watches it
    if (colour_start == kNoColour) colour_start = 0;
    const Size middle = track_pictures[1].sprite->picture();
    const Point begin = track_pictures[0].sprite->position();
    if (vertical) {
        offset_x = -(middle.width / 2);
        offset_y = -colour_start;
        area.left += begin.x;
    } else {
        offset_x = -colour_start;
        offset_y = -(middle.height / 2);
        area.top += begin.y;
    }
    area.left += offset_x;
    area.top += offset_y;
    place_track();
    set_size(size.width, size.height);
    thumb_x = thumb_y = 0;
    if (has_thumbs()) fit_thumbs();
}
Size Slider::cross_and_length(Size s) const { return vertical ? s : Size{s.height, s.width}; }
// The thumbs may reach beyond the track.
void Slider::fit_thumbs() {
    Rect all{};
    for (int i = 0; i < 3; ++i) {
        Sprite* const s = thumbs[0][i].sprite.get();
        if (!s) continue;
        const Size size = s->picture();
        const Point p = s->position();
        const Rect r{p.x, p.y, p.x + size.width, p.y + size.height};
        all = i == 0 ? r : Rect{std::min(all.left, r.left), std::min(all.top, r.top), std::max(all.right, r.right), std::max(all.bottom, r.bottom)};
    }
    const Size thumb = thumbs[0][0].sprite->canvas(), track = track_pictures[0].sprite->canvas();
    thumb_width = thumb.width;
    thumb_height = thumb.height;
    thumb_x = -(((track.width - thumb.width) >> 1) + (vertical ? 0 : offset_x));
    thumb_y = -(((track.height - thumb.height) >> 1) + (vertical ? offset_y : 0));
    const int32_t left = area.left - thumb_x, top = area.top - thumb_y;
    area = {std::min(area.left, left + all.left), std::min(area.top, top + all.top), std::max(area.right, left + all.right + (vertical ? 0 : colour_length)),
            std::max(area.bottom, top + all.bottom + (vertical ? colour_length : 0))};
}
void Slider::place_track() {
    track_x = offset_x + x;
    track_y = offset_y + y;
    const Size begin = track_pictures[0].sprite->picture(), middle = track_pictures[1].sprite->picture(), end = track_pictures[2].sprite->picture();
    if (vertical) {
        middle_x = end_x = track_x;
        middle_y = begin.height + track_y;
        end_y = length - end.height + track_y;
        track_right = track_x + middle.width;
        track_bottom = length + track_y;
    } else {
        middle_x = begin.width + track_x;
        middle_y = end_y = track_y;
        end_x = length - end.width + track_x;
        track_right = length + track_x;
        track_bottom = track_y + middle.height;
    }
}
void Slider::destroy() {
    const auto release = [&](PictureRef& p) { if (p.sprite) menu().release_picture(p.name); };
    for (PictureRef& p : track_pictures) release(p);
    for (PictureRef& p : bar_pictures) release(p);
    for (auto& looks : thumbs) for (PictureRef& p : looks) release(p);
    drawing().destroy(bar.get());
    if (text_format) host().release(text_format.get());
    destroy_base();
}

// ---- the coloured bar ----------------------------------------------------------------------------------------
// Puts the bar's pictures together and gives every pixel that is not transparent its colour from the row of colours. The coloured
// pixels decide which part of the track stands for values. (The original also writes the uncoloured bar to C:\test.spr.)
void Slider::bake() {
    Drawing& d = drawing();
    Context& to = *d.copy(d.screen());
    d.draw_on(to, *bar);
    d.make_transparent(*bar);
    d.draw(*bar_pictures[0].sprite, to, 0, 0);
    const Size begin = bar_pictures[0].sprite->picture(), middle = bar_pictures[1].sprite->picture(), end = bar_pictures[2].sprite->picture();
    if (vertical) {
        d.draw(*bar_pictures[2].sprite, to, 0, bar_length - middle.height); // not: end.height
        d.set_clip(to, {0, begin.height, middle.width, bar_length - end.height});
        if (middle.height > 0) for (int32_t at = begin.height; at < bar_length - end.height; at += middle.height) d.draw(*bar_pictures[1].sprite, to, 0, at);
    } else {
        d.draw(*bar_pictures[2].sprite, to, bar_length - middle.width, 0);
        d.set_clip(to, {begin.width, 0, bar_length - end.width, middle.height});
        if (middle.width > 0) for (int32_t at = begin.width; at < bar_length - end.width; at += middle.width) d.draw(*bar_pictures[1].sprite, to, at, 0);
    }
    d.destroy(&to);

    if (colours[1] == kBetween) {
        const auto between = [&](Colour mask) { return ((colours[0] & mask) + (colours[2] & mask)) >> 1 & mask; };
        colours[1] = between(0xff) + between(0xff00) + between(0xff0000);
    }
    const Size s = bar->picture();
    const Size size = cross_and_length(s);
    Pixel* const pixels = d.pixels(*bar);
    const uint32_t transparent = d.transparent_pixel(*bar);
    int32_t lowest_coloured = kNoColour, highest_coloured = 0;
    Shade colour{}, change{};
    for (int32_t i = 0; i < size.height; ++i, colour = colour + change) {
        if (const int part = i == 0 ? 0 : i == size.height / 2 ? 1 : -1; part >= 0) {
            colour = Shade::of(colours[part]);
            change = (Shade::of(colours[part + 1]) - colour) * 2 / size.height;
        }
        const int32_t place = vertical ? size.height - 1 - i : i;   // a vertical slider begins at the bottom
        for (int32_t across = 0; across < size.width; ++across) {
            Pixel& pixel = pixels[vertical ? place * s.width + across : across * s.width + place];
            if (pixel == transparent) continue;
            pixel = colour.pixel(across, i);
            lowest_coloured = std::min(lowest_coloured, place);
            highest_coloured = std::max(highest_coloured, place);
        }
    }
    colour_start = lowest_coloured;
    colour_length = highest_coloured - lowest_coloured + 1;
}

// ---- drawing ---------------------------------------------------------------------------------------------------
int32_t Slider::pixels_of(int32_t value) const {
    const double part = double(std::abs(value - first)) / double(std::abs(last - first));
    return std::max(std::min(truncate(part * colour_length), colour_length), 0);
}
void Slider::draw(Context& to, int32_t dx, int32_t dy) {
    const int32_t pixels[2] = {pixels_of(values[0]), pixels_of(values[1])};
    if (track_x != x || track_y != y) place_track();
    draw_bar(to, dx, dy, pixels);
    draw_track(to, dx, dy);
    draw_thumbs(to, dx, dy, pixels);
}
// The colours are seen between the thumbs, or from one end to the only thumb.
void Slider::draw_bar(Context& to, int32_t dx, int32_t dy, const int32_t (&pixels)[2]) {
    const Rect clip = to.clip();
    if (!whole) {
        const int32_t begin = vertical ? track_y + dy + colour_start : track_x + dx + colour_start;
        int32_t from = vertical ? clip.top : clip.left, until = vertical ? clip.bottom : clip.right;
        const bool two = has_two_thumbs(), begins_at_thumb = !reversed == bool(vertical);
        if (two || begins_at_thumb) from = std::max(from, begin + (two ? std::min(pixels[0], pixels[1]) : pixels[0]));
        if (two || !begins_at_thumb) until = std::min(until, begin + (two ? std::max(pixels[0], pixels[1]) : pixels[0]));
        drawing().set_clip(to, vertical ? Rect{clip.left, from, clip.right, until} : Rect{from, clip.top, until, clip.bottom});
    }
    drawing().draw(*bar, to, track_x + dx, track_y + dy);
    drawing().set_clip(to, clip);
}
void Slider::draw_track(Context& to, int32_t dx, int32_t dy) {
    Drawing& d = drawing();
    d.draw(*track_pictures[0].sprite, to, track_x + dx, track_y + dy);
    d.draw(*track_pictures[2].sprite, to, end_x + dx, end_y + dy);
    const Rect clip = to.clip();
    const Size s = track_pictures[1].sprite->canvas();
    const int32_t left = middle_x + dx, top = middle_y + dy;
    const Rect middle{left, top, vertical ? left + s.width : end_x + dx, vertical ? end_y + dy : top + s.height};
    d.set_clip(to, {std::max(clip.left, middle.left), std::max(clip.top, middle.top), std::min(clip.right, middle.right), std::min(clip.bottom, middle.bottom)});
    if (vertical) for (int32_t at = top; at < middle.bottom; at += s.height) d.draw(*track_pictures[1].sprite, to, left, at);
    else for (int32_t at = left; at < middle.right; at += s.width) d.draw(*track_pictures[1].sprite, to, at, top);
    d.set_clip(to, clip);
}
void Slider::draw_thumbs(Context& to, int32_t dx, int32_t dy, const int32_t (&pixels)[2]) {
    // The one under the mouse comes first, so the other one lies on it.
    int32_t thumb = hovered_thumb == 2 || held_thumb == 2 || (!hovered_thumb && !vertical);
    for (int i = 0; i < 2; ++i, thumb ^= 1) {
        if (!thumbs[thumb][0].sprite) continue;
        thumb_places_x[thumb] = track_x - thumb_x - x + (vertical ? 0 : pixels[thumb]);
        thumb_places_y[thumb] = track_y - thumb_y - y + (vertical ? pixels[thumb] : 0);
        const Look look = !hovered ? Look::Plain : held_thumb == thumb + 1 ? Look::Held : hovered_thumb == thumb + 1 ? Look::Hover : Look::Plain;
        drawing().draw(*thumbs[thumb][int(look)].sprite, to, x + thumb_places_x[thumb] + dx, y + thumb_places_y[thumb] + dy);
    }
}

// ---- values ------------------------------------------------------------------------------------------------------
void Slider::set_value(int32_t value, int32_t thumb) {
    if (has_thumbs()) value = lowest < highest ? std::min(std::max(value, lowest), highest) : std::max(std::min(value, lowest), highest);
    values[thumb] = value;
    if (!text) return;
    char shown[260];
    std::snprintf(shown, sizeof shown, text_format.get(), value);
    text->message(Message::SetText, 0, ports().share_text(shown));
}
uint32_t Slider::drag(const Point& mouse) {
    Point begin{track_x, track_y};
    window->to_outside(begin);
    const int32_t pixels = vertical ? mouse.y - begin.y : mouse.x - begin.x;
    const double exact = double((last - first) * pixels) / colour_length;
    int32_t value = truncate(first <= last ? exact + 0.5 : exact - 0.5) + first;
    const int32_t thumb = std::max(held_thumb - 1, 0);
    if (has_two_thumbs()) {                                 // they cannot pass each other
        const int32_t other = values[thumb ^ 1];
        value = (thumb == 0) == !reversed ? std::max(value, other) : std::min(value, other);
    }
    if (value == values[thumb]) return uint32_t(held_thumb);
    set_value(value, thumb);
    redraw();
    if (follows) notify(Note::SliderChanged, uint32_t(values[thumb]));
    return uint32_t(held_thumb);
}
void Slider::step_by(Towards direction) {
    int32_t by = step;
    if (by < 0) {
        double part = (highest - lowest) * 0.05;
        if (part > 0 && part < 1) part = 1;
        else if (part < 0 && part > -1) part = -1;
        by = truncate(part);
    }
    const int32_t before = values[0];
    set_value(direction == Towards::Last ? before + by : before - by, 0);
    if (values[0] == before) return;
    notify(Note::SliderStart, uint32_t(before));
    if (follows) notify(Note::SliderChanged, uint32_t(values[0]));
    notify(Note::Slider, uint32_t(values[0]));
    redraw();
}
// The track is held: the thumb moves on until it is under the mouse.
void Slider::repeat() {
    Sprite& s = *thumbs[0][0].sprite;
    const Point p = s.position();
    const Size size = s.picture();
    Point begin{thumb_places_x[0] + x + p.x, thumb_places_y[0] + y + p.y};
    window->to_outside(begin);
    const int32_t mouse = vertical ? menu().mouse_y : menu().mouse_x, from = vertical ? begin.y : begin.x;
    const int32_t until = from + (vertical ? size.height : size.width);
    const Towards now = mouse > until ? Towards::Last : mouse < from ? Towards::First : Towards::Reached;
    if (g_towards == Towards::Unknown) g_towards = now;
    if (now == Towards::Reached || now != g_towards) menu().stop_repeating();
    else step_by(now);
}
void Slider::set_thumbs(int32_t count) {
    if (count == 1) {
        for (PictureRef& p : thumbs[1]) {
            if (p.sprite) menu().release_picture(p.name);
            p.sprite = {};
        }
    } else if (count == 2) {
        PictureSeries series(thumbs[0][0].name);
        series.next = 9;
        for (int i = 0; i < 3; ++i) if (!thumbs[1][i].sprite) series.load(menu(), thumbs[1][i], i < 2);
    }
}
void Slider::attach_text(int32_t text_id, const char* format) {
    text = window->find_or_report(text_id);
    if (text_format) host().release(text_format.get());
    text_format = copy_text(format);
    set_value(values[0], 0);
}

// ---- messages ---------------------------------------------------------------------------------------------------
bool Slider::hit(int32_t dx, int32_t dy) {
    if (!has_thumbs()) return false;
    const int32_t first_asked = has_two_thumbs() && !vertical ? 0 : 1;
    for (const int32_t thumb : {first_asked, first_asked ^ 1}) {
        Sprite* const s = thumbs[thumb][0].sprite.get();
        if (!s || !drawing().hit(*s, dx - thumb_places_x[thumb], dy - thumb_places_y[thumb])) continue;
        if (hovered_thumb != thumb + 1) redraw();
        hovered_thumb = thumb + 1;
        return true;
    }
    hovered_thumb = kTrack;
    const int32_t px = dx + x, py = dy + y;
    return px >= track_x && px <= track_right && py >= track_y && py <= track_bottom;
}
uint32_t Slider::press() {
    if (!has_thumbs()) return 0;
    const int32_t thumb = hovered_thumb;
    if (thumb == kTrack) {
        g_towards = Towards::Unknown;
        menu().start_repeating(*window, *this);
        held_thumb = kTrack;
        grabs_mouse = 1;
        return 1;
    }
    held_thumb = thumb;
    redraw();
    grabs_mouse = 1;
    if (thumb > 0) notify(Note::SliderStart, uint32_t(values[thumb - 1]));
    play_sound(2);
    return uint32_t(held_thumb);
}
uint32_t Slider::release(const Point& mouse) {
    menu().stop_repeating();
    if (!has_thumbs()) return 0;
    const int32_t thumb = held_thumb;
    held_thumb = 0;
    redraw();
    grabs_mouse = 0;
    Point p = mouse;
    window->to_inside(p);
    hovered = contains(p.x, p.y);
    if (thumb > 0) notify(Note::Slider, uint32_t(values[thumb - 1]));
    return uint32_t(held_thumb);
}
uint32_t Slider::message(Message m, int32_t value, uint32_t data) {
    switch (m) {
    case Message::MouseMove:
        if (!hovered) {
            hovered = 1;
            redraw();
        }
        return held_thumb > 0 ? drag(*pointer<Point>(data)) : uint32_t(held_thumb);
    case Message::MouseLeave:
        if (!hovered) return uint32_t(held_thumb);
        if (held_thumb) return 1;
        hovered = hovered_thumb = 0;
        redraw();
        return 0;
    case Message::LeftPress: return press();
    case Message::LeftRelease: return release(*pointer<Point>(data));
    case Message::RightPress: drag(*pointer<Point>(data)); return 0;
    case Message::Cancel:
        menu().stop_repeating();
        if (held_thumb) {
            held_thumb = hovered = 0;
            redraw();
            grabs_mouse = 0;
        }
        return 0;
    case Message::SetColours:
        std::copy_n(pointer<Colour>(data), 3, colours);
        ports().bake(*this);
        return 1;
    case Message::SetFollowing: follows = value; return 0;
    case Message::SetFirst: first = lowest = value; return 0;
    case Message::GetFirst: return uint32_t(first);
    case Message::SetLast:
        last = highest = value;
        redraw();
        return 0;
    case Message::GetLast: return uint32_t(last);
    case Message::SetValue: {
        const int32_t before = values[data];
        set_value(value, int32_t(data));
        if (values[data] != before) redraw();
        return 0;
    }
    case Message::GetValue: return uint32_t(values[data]);
    case Message::AttachText:
        if (value == -1) text = {};
        else attach_text(value, pointer<char>(data));
        return 0;
    case Message::SetReversed: reversed = value; return 0;
    case Message::IsReversed: return uint32_t(reversed);
    case Message::SetThumbs: set_thumbs(value); return 0;
    case Message::SetWhole: whole = value; return 0;
    case Message::SetLowest: lowest = value; return 0;
    case Message::SetHighest: highest = value; return 0;
    case Message::GetSliderStyle: return uint32_t(style);
    case Message::Step: step_by(value ? Towards::First : Towards::Last); return 0;
    case Message::GetStep: return uint32_t(step);
    case Message::SetStep: step = value; return 0;
    case Message::GetThumbPosition: *pointer<Point>(data) = {thumb_places_x[value] + x, thumb_places_y[value] + y}; return 0;
    case Message::Repeat: repeat(); return 0;
    case Message::HasColour: case Message::HasActiveColour: case Message::HasHoverColour: case Message::HasWidth: return 1;
    case Message::ColourOf: return colours[0];
    case Message::ActiveColourOf: return colours[1];
    case Message::HoverColourOf: return colours[2];
    case Message::WidthOf: return uint32_t(length);
    default: return 0;
    }
}
} // namespace pc2::sim::gui
