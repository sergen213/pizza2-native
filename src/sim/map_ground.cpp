// The picture of a city. The shadows of buildings and trees are drawn into it once, because they hardly ever change.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include "sim/archive_file.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/map_walk.h"
#include "sim/picture.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
constexpr uint8_t kNoShadow = 0xff;                 // the others are lights: the smaller, the darker
} // namespace

void Map::make_shades() {
    const uint8_t* const colours = picture()->palette()->file.get();
    int16_t channels[3][Palette::kColours];
    for (int32_t i = 0; i < Palette::kFileBytes; ++i) channels[i % 3][i / 3] = colours[i];
    for (int32_t index = 0; index < Palette::kColours; ++index)
        for (int32_t light = 0; light < 256; ++light) {
            int16_t distance[Palette::kColours];
            const auto wanted = [&](int32_t channel) { return int16_t(colours[3 * index + channel] * light >> 8); };
            const int16_t blue = wanted(0), green = wanted(1), red = wanted(2);
            for (int32_t i = 0; i < Palette::kColours; ++i)
                distance[i] = int16_t(std::abs(channels[0][i] - blue) + std::abs(channels[1][i] - green) + std::abs(channels[2][i] - red));
            shades()[light][index] = uint8_t(std::ranges::min_element(distance) - distance);
        }
}
void Map::restore_picture(const Rect& part) {
    char name[256];
    drawing_ports().city_picture_name(name);
    ArchiveFile f(*from_address<Archives>(library()->container()), name);
    if (!f) return;
    struct __attribute__((packed)) {
        uint8_t text_bytes, unused[4];
        int16_t colours;
        uint8_t colour_bits, reserved[4];
        int16_t width, height;
        uint8_t end[2];
    } header;
    static_assert(sizeof header == 18);
    f.read(&header, sizeof header);
    const uint32_t first = sizeof header + header.text_bytes + uint32_t(header.colours * header.colour_bits >> 3);
    const Point at = place_in_picture(part.left, part.top);
    for (int32_t i = 0; i < part.bottom - part.top; ++i) {
        f.seek(first + uint32_t((header.height - 1 - at.y - i) * header.width + at.x)); // the file begins with the lowest row
        f.read(picture()->data().get() + (at.y + i) * picture()->width() + at.x, uint32_t(part.right - part.left));
    }
}
void Map::bake_ground(const Rect* wanted) {
    if (!picture()) return;
    const int32_t width = picture()->width(), height = picture()->height();
    Rect part{view_min_x() + view_margin_left(), view_min_y() - view_margin_top(), view_min_x() - view_margin_right() + width,
        view_min_y() + view_margin_bottom() + height};
    if (wanted) {                                   // what of it is in the picture
        const Point origin = place_in_picture(0, 0);
        part = {std::max(wanted->left, -origin.x), std::max(wanted->top, -origin.y), std::min(wanted->right, width - origin.x),
            std::min(wanted->bottom, height - origin.y)};
    }
    // In pieces as large as the view. The last ones reach beyond the part, where shadows get darker every time.
    const Size view = drawing_ports().view_size(), piece{std::min(part.right - part.left, view.width), std::min(part.bottom - part.top, view.height)};
    auto* const shadows = static_cast<Picture*>(host().allocate(Picture::kBytes));
    shadows->vtable() = host().vtable(Class::Picture);
    shadows->create(piece.width, piece.height, 8);
    canvas() = drawing_ports().display_surface().new_child();
    shadows->aim(*canvas());
    if (shown()) make_shades();
    else restore_picture(part);
    shown() = 0;
    for (int32_t y = part.top; y < part.bottom; y += view.height)
        for (int32_t x = part.left; x < part.right; x += view.width) {
            std::memset(shadows->data().get(), kNoShadow, size_t(piece.width) * size_t(piece.height));
            view_x() = x;
            view_y() = y;
            draw_shadows();
            drawing_ports().darken_ground(*this, *shadows);
        }
    host().destroy(canvas().get());
    host().destroy(shadows);
    canvas() = nullptr;
}
void Map::draw_shadows() {
    if (!draws_objects()) return;
    Rect whole{view_min_x() - cell_width() * map_ports().view_columns(), view_min_y() - cell_height() * map_ports().view_rows(),
        view_min_x() + picture()->width(),
                     view_min_y() + picture()->height()};
    for_cells(whole, lines_in(whole), [&](Cell& c) {
        const int32_t number = c.state->object.sprite;
        if (number < 0) return;
        Sprite* const shadow = library()->sprites()[number].shadow.get();
        const Point at = place_in_view(c, *library()->sprite(number));
        if (shadow) shadow->darken(*canvas(), at.x, at.y);
    });
}
void Map::darken_ground(Picture& shadows) {
    const Point at = place_in_picture(view_x(), view_y());
    const int32_t left = std::max(at.x, 0), right = std::min(at.x + shadows.width(), picture()->width());
    const int32_t bottom = std::min(at.y + shadows.height(), picture()->height());
    for (int32_t y = std::max(at.y, 0); y < bottom; ++y) {
        uint8_t* const to = picture()->data().get() + y * picture()->width();
        const uint8_t* const light = shadows.data().get() + (y - at.y) * shadows.width() - at.x;
        for (int32_t x = left; x < right; ++x) if (light[x] != kNoShadow) to[x] = shades()[light[x]][to[x]];
    }
}
} // namespace pc2::sim
