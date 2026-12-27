// An element on which the game draws curves and bars.
#include "sim/gui_canvas.h"
#include <algorithm>
#include <cmath>
#include <cstdlib>
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/rounding.h"

namespace pc2::sim::gui {
constexpr Colour kGreen = 0xff00;                           // what is transparent

void Canvas::create(int32_t new_id, int32_t new_x, int32_t new_y, int32_t width, int32_t height, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::Canvas);
    unused_effects.create();
    left_held = right_held = 0;
    draw_function = elapsed = 0;
    unused_swap = unused_effect_is_old = 0;
    unused_second_context = {};
    unused_second_sprite = unused_effect_sprite = {};
    unused_effect_element = {};
    set_size(width, height);
    context = drawing_ports().display_surface().new_child();
    sprite = new_sprite(std::max(width, 1), std::max(height, 1));
    sprite->set_key(to_16_bits(kGreen));
    sprite->fill(Sprite::kInvisible);
    sprite->aim(*context);
}
void Canvas::destroy() {
    stop_drawing();
    delete_sprite(sprite.get());
    delete_surface(context.get());
    unused_effects.destroy();
    destroy_base();
}
void Canvas::draw(Surface& to, int32_t dx, int32_t dy) {
    if (draw_function && !ports().call(draw_function, {address_of(this), draw_argument})) stop_drawing();
    sprite->draw(to, x + dx, y + dy);
}
uint32_t Canvas::message(Message m, int32_t, uint32_t data) {
    switch (m) {
    case Message::MouseMove:
        notify(Note::GraphicMove, data);
        hovered = 1;
        return held();
    case Message::MouseLeave: hovered = 0; return held();
    case Message::LeftPress:
        notify(Note::GraphicLeftPress, data);
        left_held = 1;
        return held();
    case Message::LeftRelease:
        if (hovered) notify(Note::Graphic);
        notify(Note::GraphicLeftRelease, data);
        left_held = 0;
        return held();
    case Message::RightPress:
        notify(Note::GraphicRightPress, data);
        right_held = 1;
        return held();
    case Message::RightRelease:
        notify(Note::GraphicRightRelease, data);
        right_held = 0;
        return held();
    case Message::Cancel: hovered = left_held = right_held = 0; return 0;
    case Message::GetContent: return address_of(this);
    case Message::HasWidth: case Message::HasHeight: return 1;
    case Message::WidthOf: return uint32_t(size().width);
    case Message::HeightOf: return uint32_t(size().height);
    default: return 0;
    }
}
// Thin lines are hard to meet, so the neighbours count too.
bool Canvas::hit(int32_t dx, int32_t dy) {
    const Size s = size();
    if (dx < 0 || dy < 0 || dx >= s.width || dy >= s.height) return false;
    const uint32_t transparent = uint32_t(sprite->invisible());
    const Pixel* const pixels = sprite->wide_pixels();
    for (int32_t row = std::max(dy - 1, 0); row <= std::min(dy + 1, s.height - 1); ++row)
        for (int32_t column = std::max(dx - 1, 0); column <= std::min(dx + 1, s.width - 1); ++column)
            if (pixels[row * s.width + column] != transparent) return true;
    return sprite->is_visible_at(dx, dy);
}
void Canvas::set_draw_function(uint32_t function, uint32_t argument) {
    if (!ticking) {
        elapsed = 0;
        menu().ticking.add(this);
        ticking = 1;
    }
    draw_argument = argument;
    draw_function = function;
}
void Canvas::stop_drawing() {
    if (ticking) {
        menu().ticking.remove(address_of(this));
        ticking = 0;
    }
    draw_argument = draw_function = 0;
}
void Canvas::tick(uint32_t ms) {
    elapsed += ms;
    if (elapsed <= kRedrawMs) return;
    do elapsed -= kRedrawMs; while (elapsed > kRedrawMs);
    redraw();
}

void Canvas::clear() { sprite->fill(Sprite::kInvisible); }
void Canvas::plot(int32_t px, int32_t py, const Brush& brush) {
    if (brush.kind == Brush::Stamp) brush.sprite->draw(*context, px, py);
    else if (brush.kind == Brush::OnePixel) {
        if (const Size s = size(); px >= 0 && py >= 0 && px < s.width && py < s.height) context->pixels()[context->row() * py + px] = Pixel(brush.pixel);
    }
}
void Canvas::line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush* brush) { ports().draw_line(*this, {x0, y0}, {x1, y1}, brush); }
void Canvas::line_pixels(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush* brush) {
    if (!brush || (brush->kind == Brush::Stamp && !brush->sprite)) return;
    const Rect clip = context->clip();
    if (x0 == x1) {
        if (x0 < clip.left || x0 >= clip.right) return;
        for (int32_t py = std::max(std::min(y0, y1), clip.top); py <= std::min(std::max(y0, y1), clip.bottom - 1); ++py) plot(x0, py, *brush);
        return;
    }
    if (y0 == y1) {
        if (y0 < clip.top || y0 >= clip.bottom) return;
        for (int32_t px = std::max(std::min(x0, x1), clip.left); px <= std::min(std::max(x0, x1), clip.right - 1); ++px) plot(px, y0, *brush);
        return;
    }
    const int32_t width = std::abs(x1 - x0), height = std::abs(y1 - y0), right = x0 < x1 ? 1 : -1, down = y0 < y1 ? 1 : -1;
    const bool flat = height <= width;
    const int32_t longer = flat ? width : height, shorter = flat ? height : width;
    plot(x0, y0, *brush);
    for (int32_t i = 0, error = -longer; i < longer; ++i) {
        error += shorter * 2;
        const bool aside = error >= 0;
        if (aside) error -= longer * 2;
        if (flat || aside) x0 += right;
        if (!flat || aside) y0 += down;
        plot(x0, y0, *brush);
    }
}
void Canvas::line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, Colour colour) {
    const Brush brush{Brush::OnePixel, nullptr, to_16_bits(colour)};
    line(x0, y0, x1, y1, &brush);
}
void Canvas::frame(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour colour) {
    const Point corners[] = {{left, top}, {right, top}, {right, bottom}, {left, bottom}, {left, top}};
    const Brush brush{Brush::OnePixel, nullptr, to_16_bits(colour)};
    for (int i = 0; i < 4; ++i) line(corners[i].x, corners[i].y, corners[i + 1].x, corners[i + 1].y, &brush);
}
void Canvas::fill(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour colour) { ports().fill(*this, {left, top, right, bottom}, colour); }
void Canvas::fill_pixels(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour colour) {
    const Size s = size();
    const Pixel pixel = to_16_bits(colour);
    left = std::max(left, 0);
    if (right >= s.width) right = s.width - 1;
    Pixel* const pixels = sprite->wide_pixels();
    for (int32_t row = std::max(top, 0); row <= std::min(bottom, s.height - 1); ++row) std::fill_n(pixels + row * s.width + left, right - left, pixel);
}
// A disc, drawn from the middle row up and down at once.
Brush* Canvas::round_brush(Colour colour, int32_t diameter) {
    const Pixel pixel = to_16_bits(colour);
    if (diameter < 1) return nullptr;
    const Pixel transparent = to_16_bits(kGreen);
    Sprite* const disc = new_sprite(diameter, diameter, transparent, Sprite::kHasPosition);
    disc->fill(transparent);
    disc->set_key(transparent);
    auto* const brush = static_cast<Brush*>(host().allocate(sizeof(Brush)));
    brush->sprite = disc;
    brush->kind = Brush::Stamp;
    Pixel* const pixels = disc->wide_pixels();
    if (diameter == 1) {
        disc->fill(pixel);
        return brush;
    }
    const int32_t half = diameter >> 1, odd = diameter & 1;
    if (disc->flags() & Sprite::kHasPosition) disc->left() = disc->top() = int16_t(-half);
    Pixel *lower = pixels + half * diameter + half, *upper = odd ? lower : lower - diameter;
    const double radius = half, step = odd ? 1.0 : radius / (half - 1); // an even one has two middle rows
    for (double y = 0; y <= radius; y += step, lower += diameter, upper -= diameter) {
        const int32_t reach = std::max(truncate(std::sqrt(radius * radius - y * y)), 1);
        for (int32_t i = -reach; i < reach + odd; ++i) lower[i] = upper[i] = pixel;
    }
    return brush;
}
void Canvas::delete_brush(Brush* brush) {
    if (!brush) return;
    if (brush->kind == Brush::Stamp) delete_sprite(brush->sprite.get());
    host().release(brush);
}
} // namespace pc2::sim::gui
