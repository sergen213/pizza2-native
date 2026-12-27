// What people, buildings and views ask of a map.
#include <vector>
#include "sim/archives.h"
#include "sim/changed_area.h"
#include "sim/drawing_ports.h"
#include "sim/furniture.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"
#include "sim/person.h"
#include "sim/restaurant.h"

namespace pc2::sim {
namespace {
constexpr int32_t kConcrete = 0x34e, kCrates = 0x351, kStock = 0x355;    // sprites of the ground
constexpr int32_t kFirstDirt = 0x19, kLastDirt = 0x20;                  // sprites of the object layer
Node* any_of(const std::vector<Node*>& nodes) { return nodes.empty() ? nullptr : nodes[random().in_range(0, uint32_t(nodes.size() - 1))]; }
Rect picture_at(Point p, Sprite& s) {
    const Point inside = s.position();
    const Size size = s.picture();
    p = {p.x + inside.x, p.y + inside.y};
    return {p.x, p.y, p.x + size.width, p.y + size.height};
}
struct TemporaryList {                                      // its entries are on the game's heap
    List list;
    TemporaryList() { list.create(0); }
    ~TemporaryList() { list.destroy(); }
    TemporaryList(const TemporaryList&) = delete;
    List* operator->() { return &list; }
};
} // namespace

template <class Test> std::vector<Node*> Map::walkable_nodes(Test on) {
    std::vector<Node*> found;
    for (int32_t i = 0; i < cell_count(); ++i)
        if (CellState* const s = cell(i)->state.get(); s && s->node != -1 && s->walkable && on(*s)) found.push_back(footpaths().get() + s->node);
    return found;
}
Node* Map::random_floor(bool only_clean, bool also_kitchen, bool also_store) {
    return any_of(walkable_nodes([&](const CellState& s) {
        const int32_t ground = s.ground.sprite, dirt = s.object.sprite;
        return (ground == kConcrete || (also_kitchen && is_kitchen(ground)) || (also_store && ground == kStock))
            && !(only_clean && dirt >= kFirstDirt && dirt <= kLastDirt);
    }));
}
Node* Map::random_store_floor() { return any_of(walkable_nodes([](const CellState& s) { return s.ground.sprite == kStock; })); }

Node* Map::beside_nearest_furniture(Person& person, Restaurant& r, int32_t& tile, int32_t& direction) {
    constexpr int32_t kFar = 200'000, kLastUseful = 6;                  // kinds of furniture; behind them are boxes and litter
    Point from{0, 0};
    if (Figure* const f = person.figure().get()) f->animations()->position(f->animation(), from.x, from.y);
    from = {from.x + feet_x(), from.y + feet_y()};
    Furniture* nearest = nullptr;
    int32_t shortest = kFar;
    for (int32_t i = 0; i < r.furniture().count; ++i) {
        Furniture* const f = r.furniture().at<Furniture>(i);
        if (!f || !f->kind() || f->kind() > kLastUseful || f->condition() <= 0) continue;
        const Point there = middle(*cell(f->tile()));
        const int32_t distance = map_distance(from.x, from.y, there.x, there.y);
        if (distance < shortest && !r.is_seat_taken(*f, &person)) { shortest = distance; nearest = f; }
    }
    if (!nearest) return nullptr;
    tile = nearest->tile();

    TemporaryList places;                             // cells
    std::vector<int32_t> directions;
    {
        const WorkList cells(cells_under(*nearest));
        for (int32_t i = 0; i < cells->count; ++i)
            for (int32_t side = 0; side < Node::kLinks; ++side) {
                Cell* const c = neighbour(cells->at<Cell>(i), Side(side));
                if (!c->state->walkable || c->state->node == -1) continue;
                places->add(c);
                directions.push_back(side ^ 2);             // looks back
            }
    }
    if (directions.empty()) return nullptr;
    const auto chosen = int32_t(random().in_range(0, uint32_t(places->count - 1)));
    direction = directions[size_t(chosen)];
    return node(Graph::Footpaths, places->at<Cell>(chosen)->state->node);
}
int32_t Map::store_places(Point* to) {
    int32_t found = 0;
    for (int32_t row = 0; row < rows(); ++row)
        for (int32_t column = 0; column < columns(); ++column) {
            const CellState* const s = cell(row * columns() + column)->state.get();
            if (!s || s->ground.sprite != kCrates) continue;
            to[found++] = {column, row};
            if (found == kMostStorePlaces) return found;
        }
    return found;
}
void Map::load_floor(const char* file) {
    const Locked lock(map_ports().view_lock());
    host().destroy(floor().get());
    floor() = new_sprite(drawing_ports().display_surface(), *from_address<Archives>(library()->container()), file);
    changed() = 1;
}

void Map::show_colour(int32_t place, uint8_t colour) { if (CellState* const s = cell(place)->state.get()) s->flags[1] = colour; }
void Map::show_lights(int32_t place, uint8_t lights) {
    CellState* const s = cell(place)->state.get();
    if (!s || s->flags[2] == lights) return;
    s->flags[2] = lights;
    if (map_ports().has_changed_area()) redraw_object(*cell(place));
}
void clear_marks(Cell& c) {
    if (!c.state) return;
    c.state->marks = -1;
    std::ranges::fill(c.state->flags, uint8_t(0));
}

Rect Map::object_area(const Cell& c) {
    if (Sprite* const s = library()->sprite(c.state->object.sprite)) return picture_at(place_in_view(c, *s), *s);
    constexpr int32_t kAround = 64;
    const Point m = middle(c);                              // on the map, not in the view
    return {m.x - kAround, m.y - kAround, m.x + kAround, m.y + kAround};
}
void Map::redraw_object(const Cell& c) { map_ports().changed_area().add(object_area(c)); }
void Map::redraw_ghost() {
    if (game().placed_column() == -1) return;
    if (Sprite* const s = library()->sprite(ghost()->state->object.sprite)) map_ports().changed_area().add(picture_at(place_in_view(*ghost(), *s), *s));
}
void Map::redraw_table(const Cell& c) {
    constexpr int32_t kAround = 30, kHigher = 30;           // plates stand above the middle
    const Point m = middle(c);
    const int32_t x = m.x - view_x(), y = m.y - view_y() - kHigher;
    map_ports().changed_area().add({x - kAround, y - kAround, x + kAround, y + kAround});
}
Rect Map::visible_part() {
    return {view_min_x() + view_margin_left(), view_min_y() - view_margin_top(), picture_end_x() - view_margin_right(), picture_end_y() + view_margin_bottom()};
}
} // namespace pc2::sim
