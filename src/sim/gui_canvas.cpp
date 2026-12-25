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
    reserved_84.create();
    left_held = right_held = 0;
    draw_function = elapsed = 0;
    reserved_78 = reserved_6c = reserved_64 = reserved_7c = reserved_80 = reserved_98 = 0;
    set_size(width, height);
    Drawing& d = drawing();
    context = d.copy(d.screen());
    sprite = d.new_sprite(std::max(width, 1), std::max(height, 1), 0);
    d.set_transparent_pixel(*sprite, d.pixel(*context, kGreen));
    d.make_transparent(*sprite);
    d.draw_on(*context, *sprite);
}
void Canvas::destroy() {
    stop_drawing();
    drawing().destroy(sprite.get());
    drawing().destroy(context.get());
    reserved_84.destroy();
    destroy_base();
}
void Canvas::draw(Context& to, int32_t dx, int32_t dy) {
    if (draw_function && !ports().call(draw_function, {address_of(this), draw_argument})) stop_drawing();
    drawing().draw(*sprite, to, x + dx, y + dy);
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
    const uint32_t transparent = drawing().transparent_pixel(*sprite);
    const Pixel* const pixels = drawing().pixels(*sprite);
    for (int32_t row = std::max(dy - 1, 0); row <= std::min(dy + 1, s.height - 1); ++row)
        for (int32_t column = std::max(dx - 1, 0); column <= std::min(dx + 1, s.width - 1); ++column)
            if (pixels[row * s.width + column] != transparent) return true;
    return drawing().hit(*sprite, dx, dy);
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

void Canvas::clear() { drawing().make_transparent(*sprite); }
void Canvas::plot(int32_t px, int32_t py, const Brush& brush) {
    if (brush.kind == Brush::Stamp) drawing().draw(*brush.sprite, *context, px, py);
    else if (brush.kind == Brush::OnePixel) {
        if (const Size s = size(); px >= 0 && py >= 0 && px < s.width && py < s.height) context->pixels()[context->row_pixels() * py + px] = Pixel(brush.pixel);
    }
}
void Canvas::line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, const Brush* brush) {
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
    ports().draw_line(*this, {x0, y0}, {x1, y1}, {Brush::OnePixel, nullptr, drawing().pixel(*context, colour)});
}
void Canvas::frame(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour colour) {
    const Point corners[] = {{left, top}, {right, top}, {right, bottom}, {left, bottom}, {left, top}};
    const Brush brush{Brush::OnePixel, nullptr, drawing().pixel(*context, colour)};
    for (int i = 0; i < 4; ++i) ports().draw_line(*this, corners[i], corners[i + 1], brush);
}
void Canvas::fill(int32_t left, int32_t top, int32_t right, int32_t bottom, Colour colour) {
    const Size s = size();
    const Pixel pixel = drawing().pixel(*context, colour);
    left = std::max(left, 0);
    if (right >= s.width) right = s.width - 1;
    Pixel* const pixels = drawing().pixels(*sprite);
    for (int32_t row = std::max(top, 0); row <= std::min(bottom, s.height - 1); ++row) std::fill_n(pixels + row * s.width + left, right - left, pixel);
}
// A disc, drawn from the middle row up and down at once.
Brush* Canvas::round_brush(Colour colour, int32_t diameter) {
    Drawing& d = drawing();
    const Pixel pixel = d.pixel(*context, colour);
    if (diameter < 1) return nullptr;
    const Pixel transparent = d.pixel(*context, kGreen);
    Sprite* const disc = d.new_sprite(diameter, diameter, transparent, false, true);
    d.fill(*disc, transparent);
    d.set_transparent_pixel(*disc, transparent);
    auto* const brush = static_cast<Brush*>(host().allocate(sizeof(Brush)));
    brush->sprite = disc;
    brush->kind = Brush::Stamp;
    Pixel* const pixels = d.pixels(*disc);
    if (diameter == 1) {
        d.fill(*disc, pixel);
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
    if (brush->kind == Brush::Stamp) drawing().destroy(brush->sprite.get());
    host().release(brush);
}
} // namespace pc2::sim::gui
