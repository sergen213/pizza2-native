// The cells of a map: places, neighbours, and who can walk there.
#include "sim/map.h"
#include <algorithm>
#include <cstdlib>
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/motions.h"
#include "sim/picture.h"

namespace pc2::sim {
namespace {
constexpr int32_t kFar = 1'000'000;
// Ground marks in rooms, by their names in Isodaten.idx.
constexpr int32_t kEntrance = 0x34d, kConcrete = 0x34e, kForService = 0x350, kCrates = 0x351, kKitchen = 0x352, kStock = 0x355;
constexpr int32_t kFirstDirt = 0x19, kLastDirt = 0x20, kFirstWall = 0x356, kLastWall = 0x602;
} // namespace

int32_t map_distance(int32_t x1, int32_t y1, int32_t x2, int32_t y2) { return 3 * std::abs(x1 - x2) + 4 * std::abs(y1 - y2); }

bool is_floor(int32_t sprite) { return sprite >= kEntrance && sprite <= kStock; }
bool is_kitchen(int32_t sprite) { return sprite == kKitchen; }
bool is_stock(int32_t sprite) { return sprite == kStock || sprite == kCrates; }
bool is_for_guests(int32_t sprite) { return sprite == kConcrete || sprite == kForService; }
bool can_walk_over(int32_t s) { return s == kNoSprite || (s >= kFirstWall && s <= kLastWall) || (s >= kFirstDirt && s <= kLastDirt); }

Side side_of(Heading h) {
    switch (h) {
    case Heading::DownLeft: return Side::NextRow;
    case Heading::Down: return Side::Below;
    case Heading::DownRight: return Side::NextColumn;
    case Heading::Right: return Side::Right;
    case Heading::UpRight: return Side::PreviousRow;
    case Heading::Up: return Side::Above;
    case Heading::UpLeft: return Side::PreviousColumn;
    case Heading::Left: return Side::Left;
    }
    return Side::NextRow;
}

// ---- finding cells -------------------------------------------------------------------------------------------
Cell* Map::cell(int32_t column, int32_t row) {
    return column >= 0 && column < columns() && row >= 0 && row < rows() ? cell(row * columns() + column) : nullptr;
}
int32_t Map::distance_to_cell(int32_t x, int32_t y, int32_t number) {
    if (number < 0 || number >= cell_count()) return kFar; // the original takes one more, which is other memory
    const Point m = middle(*cell(number));
    return map_distance(x, y, m.x, m.y);
}
Cell* Map::cell_at(int32_t x, int32_t y, From from, bool even) {
    if (from == From::View) { x += view_x(); y += view_y(); }
    // A first guess: down the left edge to the right line, then along this line. The nearest of it and its neighbours is it.
    const int32_t half_row = cell_height() >> 1, count = cell_count();
    int32_t guess = (y - cell_height()) / half_row * columns();
    if (guess >= count) {
        const int32_t last_row = count - columns() + 1;
        guess = last_row + (y - cell(last_row)->y - cell_height()) / half_row;
        if (guess > count) return nullptr;
    }
    const bool exists = guess >= 0 && guess < count;        // above the map and behind its last cell the original reads other memory, mostly zeros
    const int32_t right = x - (exists ? cell(guess)->x : 0);
    if (right < 0) return nullptr;
    guess -= right / cell_width() * (columns() - 1);

    int32_t nearest = guess, smallest = distance_to_cell(x, y, guess);
    const int32_t row = columns();
    for (const int32_t step : {1, row + 1, row, row - 1, -1, -1 - row, -row, 1 - row}) {
        const int32_t distance = distance_to_cell(x, y, guess + step);
        if (distance >= smallest) continue;
        smallest = distance;
        nearest = guess + step;
    }
    if (nearest < 0 || nearest >= count) return nullptr;
    if (even) nearest = nearest / row / 2 * 2 * row + nearest % row / 2 * 2;
    return cell(nearest);
}
Cell* Map::neighbour(Cell* from, Side side) {
    const int32_t column = from->state->number % columns(), row = from->state->number / columns();
    switch (side) {
    case Side::NextRow: return cell(column, row + 1);
    case Side::NextColumn: return cell(column + 1, row);
    case Side::PreviousRow: return cell(column, row - 1);
    case Side::PreviousColumn: return cell(column - 1, row);
    case Side::Below: return cell(column + 1, row + 1);
    case Side::Right: return cell(column + 1, row - 1);
    case Side::Above: return cell(column - 1, row - 1);
    case Side::Left: return cell(column - 1, row + 1);
    }
    return from;
}
Cell* Map::beside_seat(int32_t number, int32_t sequence) {
    const int32_t own = cell(number)->state->number, column = own % columns(), row = own / columns();
    switch (sequence) {
    case motion::kGuestEats: return cell(column + 1, row + 4);
    case motion::kGuestEats + 1: return cell(column + 4, row + 1);
    case motion::kGuestEats + 2: return cell(column + 1, row - 2);
    case motion::kGuestEats + 3: return cell(column - 2, row + 1);
    default: return cell(column, row);
    }
}

// ---- places of pictures --------------------------------------------------------------------------------------
Point Map::middle(const Cell& c) { return {c.x + (cell_width() >> 1), c.y + (cell_height() >> 1) + cell_height()}; }
Point Map::place_in_view(const Cell& c, Sprite& sprite) {
    const Size size = sprite.canvas();
    Point p{c.x + (cell_width() >> 1) - (size.width >> 1) - view_x(), c.y - view_y()};
    if (is_room() || size.width > cell_width()) p.y += 3 * cell_height() - size.height;
    return p;
}
Point Map::place_in_view(const Cell& c, AnimationSet& set) {
    const int32_t width = set.canvas_width(), height = set.canvas_height();
    Point p{c.x + (cell_width() >> 1) - (width >> 1) - view_x(), c.y - view_y()};
    if (width > cell_width()) p.y -= (height >> 1) + cell_height();
    return p;
}
Sprite* Map::largest_sprite(const Cell& c, Size& size) {
    Sprite* const ground = library()->sprite(c.state->ground.sprite);
    Sprite* const object = library()->sprite(c.state->object.sprite);
    const Size a = ground ? ground->canvas() : Size{0, 0}, b = object ? object->canvas() : Size{0, 0};
    size = {std::max(a.width, b.width), std::max(a.height, b.height)};
    return object;
}
void Map::put_sprite(Cell& c, int32_t sprite, int32_t layer) {
    if (layer == -1) layer = library()->sprites()[sprite].layer;
    c.state->layer(layer).sprite = sprite;
}
void Map::set_ghost(const Cell& c) {
    ghost()->x = c.x;
    ghost()->y = c.y;
    *ghost()->state = *c.state;
    ghost()->state->ground.sprite = ghost()->state->object.sprite = ghost_sprite();
}

// ---- view ----------------------------------------------------------------------------------------------------
Point Map::corner_of_view(Point middle) {
    const Size view = drawing_ports().view_size();
    return {middle.x - (view.width >> 1), middle.y - (view.height >> 1)};
}
void Map::left_corner(Rect& area, int32_t& column, int32_t& row) {
    Cell* c = cell_at(area.left, area.top, From::Map);
    if (!c) c = cell_at(area.left + two_cells_wide(), area.top + two_cells_high(), From::Map);
    while (!c) c = cell_at(++area.left, ++area.top, From::Map);
    column = c->state->number % columns();
    row = c->state->number / columns();
}
void Map::right_corner(const Rect& area, int32_t& column, int32_t& row) {
    Cell* c = cell_at(area.right, area.top, From::Map);
    if (!c) c = cell_at(area.right - two_cells_wide_again(), area.top + two_cells_high(), From::Map);
    // The original gives up here and crashes. That happens for one picture, when another thread changes the size of the view and its place is still the old one.
    for (int32_t x = area.right, y = area.top; !c && x > area.left;) c = cell_at(--x, ++y, From::Map);
    if (!c) {
        row = 0;
        column = columns() - 1;
        return;
    }
    row = c->state->number / columns();
    column = c->state->number % columns();
}
bool Map::move_view(int32_t x, int32_t y) {
    constexpr int32_t kBottomBar = 56;
    const int32_t before_x = wanted_view_x(), before_y = wanted_view_y();
    // The largest value counts more than the smallest when the view is larger than the map.
    wanted_view_x() = std::min(std::max(x, view_min_x() + view_margin_left()), view_max_x() - view_margin_right());
    const int32_t lowest = view_max_y() + view_margin_bottom() - (map_ports().has_bottom_bar() ? kBottomBar : 0);
    wanted_view_y() = std::min(std::max(y, view_min_y() - view_margin_top()), lowest);
    return wanted_view_x() != before_x || wanted_view_y() != before_y;
}
void Map::set_view_margins() {
    view_margin_left() = 65;
    view_margin_right() = is_room() ? 0 : 65;
    view_margin_top() = is_room() ? -210 : 30;
    view_margin_bottom() = is_room() ? 40 : 30;
}
void Map::set_cell_sizes() {
    two_cells_wide() = two_cells_wide_again() = 2 * cell_width();
    two_cells_high() = 2 * cell_height();
    three_cells_high() = 3 * cell_height();
}
void Map::choose_empty_sprites() {
    SpriteLibrary& l = *library();
    if (cell_width() == kCityCell && cell_height() == kCityCell / 2) {
        l.nothing() = l.city_nothing();
        l.taken() = l.city_taken();
    } else if (cell_width() == kRoomCell && cell_height() == kRoomCell / 2) {
        l.nothing() = l.room_nothing();
        l.taken() = l.room_taken();
    }
}
Size Map::picture_size() {
    if (picture()) return {picture()->width() + 512, picture()->height() + 256};
    const Size size = ground()->picture();
    const Point position = ground()->position();
    return {size.width + position.x, size.height + position.y};
}
void Map::find_view_limits(Size view, Size view_cells) {
    const int32_t column = columns() >> 1, row = rows() >> 1, across = shown_columns() >> 1, down = shown_rows() >> 1;
    view_min_x() = cell(column - across, row + down)->x + (cell_width() >> 1);
    view_max_x() = cell(column + across, row - down)->x;
    view_min_y() = cell(column - across, row - down)->y + cell_height();
    view_max_y() = cell(column + across, row + down)->y;
    if (picture() || ground()) {
        const Size size = picture_size();
        view_max_x() = std::min(view_max_x(), view_min_x() - 2 * cell_width() * view_cells.width + size.width);
        view_max_y() = std::min(view_max_y(), view_min_y() - 2 * cell_height() * view_cells.height + size.height);
        picture_end_x() = view_max_x();
        picture_end_y() = view_max_y();
        view_max_x() -= view.width;
        view_max_y() -= view.height;
    } else {
        view_max_x() += (cell_width() >> 1) - view.width;
        view_max_y() += cell_height() - view.height;
    }
    view_max_x() = std::max(view_max_x(), view_min_x());
    view_max_y() = std::max(view_max_y(), view_min_y());
    view_x() = std::max(std::min(view_x(), view_max_x() - view_margin_right()), view_min_x() + view_margin_left());
    view_y() = std::max(std::min(view_y(), view_max_y() + view_margin_bottom()), view_min_y() - view_margin_top());
}
void Map::drop_hidden_cells(Size view_cells) {
    constexpr int32_t kTolerance = 100;
    const Size size = picture_size();
    const int32_t left = view_min_x() - cell_width() * view_cells.width, right = view_min_x() + size.width;
    const int32_t top = view_min_y() - cell_height() * view_cells.height - (is_room() ? 0 : view_margin_top());
    const int32_t bottom = view_min_y() + size.height + (is_room() ? 0 : view_margin_bottom());
    int32_t shown = 0;
    for (int32_t i = 0; i < cell_count(); ++i) {
        Cell& c = *cell(i);
        if (c.x + kTolerance < left || c.y + kTolerance < top || c.x - kTolerance > right || c.y - kTolerance > bottom) c.state = nullptr;
        else ++shown;
    }
    auto* const kept = static_cast<CellState*>(host().allocate(uint32_t(shown) * sizeof(CellState)));
    CellState* to = kept;
    for (int32_t i = 0; i < cell_count(); ++i) {
        if (!cell(i)->state) continue;
        *to = *cell(i)->state;
        cell(i)->state = to++;
    }
    host().release(states().get());
    states() = kept;
    state_count() = shown;
}
} // namespace pc2::sim
