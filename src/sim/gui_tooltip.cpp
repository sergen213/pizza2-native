// The hint beside the mouse pointer.
#include "sim/gui_tooltip.h"
#include <algorithm>
#include <cstring>
#include "sim/gui_menu.h"
#include "sim/host.h"

namespace pc2::sim::gui {
void Tooltip::create(Surface& parent, MenuSystem& m) {
    vtable = ports().tooltip_vtable();
    width = 80;
    height = 200;
    x = y = 10;
    is_shown = has_changed = 0;
    font = {};
    sprite = {};
    text = {};
    text_colour = border = 0;
    background = 0xe0ffff;
    menu = &m;
    context = parent.new_child();
}
void Tooltip::destroy() {                                   // the sprite is lost: a mistake of the original
    if (font) menu->release_font(font.get());
    if (text) host().release(text.get());
    delete_surface(context.get());
}
void Tooltip::show(int32_t new_x, int32_t new_y, Size screen, const char* new_text) {
    if (!font) return;
    lines = 0;
    if (text) host().release(text.get());
    text = copy_text(new_text);
    int32_t widest = 0;
    for (char* line = text.get(); line;) {
        ++lines;
        char* const end = std::strchr(line, '\n');
        if (end) *end = 0;
        widest = std::max(widest, font->width(line));
        line = end ? end + 1 : nullptr;
    }
    is_shown = 1;
    const Size size{widest + 8, font->line_height() * lines + 4};
    x = std::max(std::min(new_x, screen.width - size.width), 0);
    y = std::max(std::min(new_y, screen.height - size.height), 0);
    if (sprite) {                                           // it stays when it is twice as wide as needed: a mistake of the original
        const Size old = sprite->canvas();
        if (old.width / 2 != size.width || old.height != size.height) {
            delete_sprite(sprite.get());
            sprite = {};
        }
    }
    width = size.width;
    height = size.height;
    if (!sprite) sprite = new_sprite(width, height);
    sprite->aim(*context);
    sprite->fill(to_16_bits(background));
    const Pixel edge = to_16_bits(border);
    Pixel* const pixels = sprite->wide_pixels();
    std::fill_n(pixels, width, edge);
    std::fill_n(pixels + (height - 1) * width, width, edge);
    for (int32_t row = 1; row < height - 1; ++row) pixels[row * width] = pixels[row * width + width - 1] = edge;
    font->colour() = to_16_bits(text_colour);    // a pixel where a colour is meant; the same for black
    const char* line = text.get();
    for (int32_t i = 0; i < lines; ++i, line += std::strlen(line) + 1) {
        font->set_place(4, font->line_height() * i + 2, Font::Align::Left);
        font->draw(*context, line);
    }
    has_changed = 1;
}
void Tooltip::hide() {
    if (!is_shown) return;
    is_shown = 0;
    has_changed = 1;
}
void Tooltip::draw(Surface& to) {
    if (!is_shown || !sprite) return;
    sprite->draw(to, x, y);
    has_changed = 0;
}
void Tooltip::set_font(const char* file) {
    if (font) menu->release_font(font.get());
    if (file && *file) font = menu->load_font(file);
}
} // namespace pc2::sim::gui
