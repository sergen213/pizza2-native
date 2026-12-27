// The graphs that figures walk on: footpaths and roads.
#include "sim/map.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include "sim/host.h"

namespace pc2::sim {
namespace {
constexpr int32_t kEntrance = 0x34d, kExit = 0x34f, kKitchen = 0x352, kOutside = 0x354; // ground marks

// Neighbours of a cell as differences of numbers.
std::array<int32_t, 8> around(int32_t columns) {
    return {1, columns + 1, columns, columns - 1, -1, -1 - columns, -columns, 1 - columns};
}
struct TemporaryList { // on the game's heap
    List* list = static_cast<List*>(host().allocate(sizeof(List)));
    TemporaryList() { list->create(0); }
    ~TemporaryList() { list->destroy(); host().release(list); }
    TemporaryList(const TemporaryList&) = delete;
    List* operator->() const { return list; }
    List& operator*() const { return *list; }
};
struct SectionLock {
    void* section;
    explicit SectionLock(void* s) : section(s) { host().enter(s); }
    ~SectionLock() { host().leave(section); }
    SectionLock(const SectionLock&) = delete;
};
} // namespace

// ---- one node ------------------------------------------------------------------------------------------------
int32_t Node::link_count() const { return int32_t(std::ranges::count_if(links, [](int16_t l) { return l != -1; })); }
bool Node::leads_to(int32_t other) const { return std::ranges::find(links, other) != std::end(links); }
void Node::add_link(int32_t other) {
    if (int16_t* const free = std::ranges::find(links, -1); free != std::end(links)) *free = int16_t(other);
}
void Node::remove_link(int32_t other) { std::ranges::replace(links, int16_t(other), int16_t(-1)); }

// ---- finding nodes -------------------------------------------------------------------------------------------
Node* Map::node(Graph g, int32_t index) { return index == -1 ? nullptr : nodes(g).get() + index; }
Node* Map::node_with_id(Graph g, int32_t id) {
    Node* const all = nodes(g).get();
    Node* const end = all + std::max(node_count(g), 0);
    Node* const found = std::find_if(all, end, [&](const Node& n) { return n.id == id; });
    return found == end ? nullptr : found;
}
Node* Map::node_at(Graph g, int32_t x, int32_t y) {
    Node* const all = nodes(g).get();
    Node* const end = all + std::max(node_count(g), 0);
    Node* const found = std::find_if(all, end, [&](const Node& n) { return n.x - view_x() == x && n.y - view_y() == y; });
    return found == end ? nullptr : found;
}
void Map::nodes_near(List& to, const Node& from, int32_t most, int32_t distance) {
    int32_t found = 0;
    for (int32_t i = 0; i < footpath_count(); ++i) {
        const Node& n = footpaths()[i];
        if (&n == &from || std::abs(n.x - from.x) > distance || std::abs(n.y - from.y) > distance) continue;
        to.add(n.index);
        if (++found >= most) return;
    }
}
Node* Map::random_node(Graph g) { return nodes(g).get() + int32_t(random().in_range(0, uint32_t(node_count(g) - 1))); }
Node* Map::random_plain_node(Graph g) {
    Node* n;
    do n = random_node(g); while (n->kind != 0);
    return n;
}
Node* Map::random_of(const NumberList* list) {
    if (!list) return nullptr;
    int32_t place = int32_t(random().in_range(1, uint32_t(list->count)));
    constexpr int32_t kMost = 10;
    if (place > kMost) place = 1;
    return footpaths().get() + list->numbers[place - 1];
}
Node* Map::random_place(Place place) {
    std::vector<Node*> found;
    for (int32_t i = 0; i < cell_count(); ++i) {
        const CellState* const s = cell(i)->state.get();
        if (!s) continue;
        if (place == Place::Outside) {
            if (s->ground.sprite == kOutside && s->node != -1) found.push_back(&footpaths()[s->node]);
        } else if (is_for_guests(s->ground.sprite)) {
            // The edge of the guests' floor. The place is one row further down.
            const CellState& next = *cell(i + columns())->state;
            if (cell(i - columns())->state->ground.sprite == kNoSprite && s->object.sprite == kNoSprite && next.object.sprite == kNoSprite)
                found.push_back(footpaths().get() + next.node);
        }
    }
    return found.empty() ? nullptr : found[random().in_range(0, uint32_t(found.size() - 1))];
}

// ---- building a graph ----------------------------------------------------------------------------------------
Node* Map::fill_node(Graph g, Node& n, int32_t x, int32_t y) {
    if (const Cell* const c = cell_at(x, y, From::View)) n.cell = c->state->number;
    n.flags = 0;
    n.id = ++last_node_id();
    n.index = uint16_t(node_count(g));
    n.kind = 0;
    n.x = view_x() + x;
    n.y = view_y() + y;
    std::ranges::fill(n.links, int16_t(-1));
    n.unused_24 = 0;
    ++node_count(g);
    return &n;
}
Node* Map::append_node(Graph g, int32_t x, int32_t y) { return fill_node(g, nodes(g)[node_count(g)], x, y); }
Node* Map::add_node(Graph g, int32_t x, int32_t y) {
    const int32_t used = nodes(g) ? node_count(g) : 0;
    auto* const more = static_cast<Node*>(host().allocate(uint32_t(used + 1) * sizeof(Node)));
    if (nodes(g)) {
        std::copy_n(nodes(g).get(), used, more);
        host().release(nodes(g).get());
    }
    nodes(g) = more;
    return append_node(g, x, y);
}
Node* Map::choose_node(Graph g, int32_t x, int32_t y, bool* existed) {
    const Node* const last = chosen_node().get();
    const int32_t last_id = last ? last->id : 0;
    Node* const found = node_at(g, x, y);
    if (existed) *existed = found;
    chosen_node() = found ? node_with_id(g, found->id) : add_node(g, x, y);
    if (!last) return chosen_node().get();
    if (Node* const from = node_with_id(g, last_id)) { // new nodes move the old ones
        from->add_link(chosen_node()->index);
        if (g == Graph::Footpaths) chosen_node()->add_link(from->index);
    }
    return chosen_node().get();
}
void Map::link(Graph g, Node& a, Node& b) {
    const int32_t dx = a.x - b.x, dy = a.y - b.y;
    const bool on_grid = dx == 0 || dy == 0 || std::abs(dx) == 2 * std::abs(dy);
    if (!on_grid || a.leads_to(b.index)) return;
    a.add_link(b.index);
    if (g == Graph::Footpaths && !b.leads_to(a.index)) b.add_link(a.index);
}
void Map::open_nodes(Graph g) {
    for (int32_t i = 0; i < node_count(g); ++i) nodes(g)[i].flags = 0;
}
void Map::close_isolated_nodes() {
    open_nodes(Graph::Roads); // probably meant the footpaths: a closed one never opens again here
    for (int32_t i = 0; i < footpath_count(); ++i)
        if (!footpaths()[i].link_count()) footpaths()[i].flags = Node::kClosed;
}

// A line goes from the door over the given side of its cell. Where it meets a link between two nodes that are not too far
// away it gets a node, and so becomes part of the footpaths. Without a result it tries the next side.
Node* Map::connect_door(int32_t x, int32_t y, int32_t side) {
    constexpr int32_t kFirstRadius = 40, kMoreRadius = 10, kLastRadius = 800, kMostNodes = 20;
    TemporaryList near;
    const Node& door = *choose_node(Graph::Footpaths, x, y, nullptr);
    const int32_t door_index = door.index;
    chosen_node() = nullptr;
    double slope = 0, height = 0;               // y = slope * x + height
    const auto set_line = [&] {
        const Point to = middle(*neighbour(cell(door.cell), Side(side)));
        slope = double(to.y - door.y) / (to.x - door.x);
        height = door.y - door.x * slope;
    };
    set_line();
    struct { int32_t a, b; Point at; } best{};
    constexpr int32_t kFartherThanAny = 10'000'000;
    int32_t smallest = kFartherThanAny;
    for (int32_t radius = kFirstRadius; smallest == kFartherThanAny;) {
        radius += kMoreRadius;
        nodes_near(*near, door, kMostNodes, radius);
        if (radius >= kLastRadius) {
            side = side + 1 > 3 ? 0 : side + 1;
            radius = kFirstRadius;
            set_line();
        } else if (!near->live) continue;
        for (int32_t i = 0; i < near->live; ++i) {
            const Node& a = footpaths()[int32_t(near->find(i))];
            for (const int16_t l : a.links) {
                if (l == -1) continue;
                const Node& b = footpaths()[l];
                const double other_slope = double(b.y - a.y) / (b.x - a.x), other_height = a.y - a.x * other_slope;
                if (!(slope < other_slope || slope > other_slope)) continue; // parallel
                const double difference = other_slope - slope;
                const Point p{whole((height - other_height) / difference), whole((other_slope * height - other_height * slope) / difference)};
                const auto [left, right] = std::minmax(a.x, b.x);
                const auto [top, bottom] = std::minmax(a.y, b.y);
                if (p.x < left || p.x > right || p.y < top || p.y > bottom) continue;
                const bool before_door = side == 0 ? p.x < door.x && p.y > door.y : side == 1 ? p.x > door.x && p.y > door.y :
                                         side == 2 ? p.x > door.x && p.y < door.y : side == 3 ? p.x < door.x && p.y < door.y : true;
                if (!before_door) continue;
                if (const int32_t d = map_distance(door.x, door.y, p.x, p.y); d < smallest) {
                    smallest = d;
                    best = {a.index, b.index, p};
                }
                break; // the first crossing of every node
            }
        }
        near->clear();
    }
    bool existed;
    Node& crossing = *choose_node(Graph::Footpaths, best.at.x - view_x(), best.at.y - view_y(), &existed);
    chosen_node() = nullptr;
    Node &a = footpaths()[best.a], &b = footpaths()[best.b];
    link(Graph::Footpaths, footpaths()[door_index], crossing);
    link(Graph::Footpaths, a, crossing);
    link(Graph::Footpaths, b, crossing);
    if (!existed) {                             // the two are now linked through the new node
        a.remove_link(b.index);
        b.remove_link(a.index);
    }
    return &footpaths()[door_index];
}

// ---- rooms ---------------------------------------------------------------------------------------------------
void Map::build_footpaths() {
    int32_t floor = 0;
    for (int32_t i = 0; i < cell_count(); ++i) floor += cell(i)->state && is_floor(cell(i)->state->ground.sprite);
    if (footpaths()) {
        host().release_later(footpaths().get());            // somebody may just look for a way in it, while the computer players change the room
        footpath_count() = 0;
    }
    footpaths() = static_cast<Node*>(host().allocate(uint32_t(floor) * sizeof(Node)));
    for (int32_t i = 0; i < cell_count(); ++i) {
        Cell& c = *cell(i);
        if (!c.state) continue;
        if (!is_floor(c.state->ground.sprite)) { c.state->node = -1; continue; }
        const Point p = middle(c);
        append_node(Graph::Footpaths, p.x - view_x(), p.y - view_y());
        c.state->node = int16_t(footpath_count() - 1);
        c.state->walkable = can_walk_over(c.state->object.sprite);
    }
    for (int32_t i = 0; i < footpath_count(); ++i) {
        const CellState& own = *cell(footpaths()[i].cell)->state;
        if (!own.walkable) continue;
        for (const int32_t step : around(columns())) {
            const CellState* const other = cell(own.number + step)->state.get();
            if (other && other->node != -1 && other->walkable) link(Graph::Footpaths, footpaths()[i], footpaths()[other->node]);
        }
    }
    find_special_places(true, !kitchen(), true);
}
void Map::find_special_places(bool want_entrances, bool want_kitchen, bool want_exits) {
    std::vector<int32_t> found_entrances, found_kitchen, found_exits;
    if (want_entrances) host().release(entrances().get());
    if (want_exits) host().release(exits().get());
    if (want_kitchen) host().release(kitchen().get());
    for (int32_t i = 0; i < cell_count(); ++i) {
        const CellState* const s = cell(i)->state.get();
        if (!s) continue;
        const int32_t mark = s->ground.sprite;
        if (mark == kEntrance && want_entrances && s->node != -1) found_entrances.push_back(footpaths()[s->node].index);
        if (mark == kExit && want_exits && s->node != -1) found_exits.push_back(footpaths()[s->node].index);
        if (mark == kKitchen && want_kitchen) found_kitchen.push_back(s->number);
    }
    const auto keep = [](const std::vector<int32_t>& from) {
        auto* const list = static_cast<NumberList*>(host().allocate(uint32_t(from.size() + 1) * sizeof(int32_t)));
        list->count = int32_t(from.size());
        std::ranges::copy(from, list->numbers);
        return list;
    };
    if (want_entrances) entrances() = found_entrances.empty() ? nullptr : keep(found_entrances);
    if (want_exits) exits() = found_exits.empty() ? nullptr : keep(found_exits);
    if (want_kitchen && !found_kitchen.empty()) kitchen() = keep(found_kitchen);
}
void Map::find_room_corners() {
    constexpr int32_t kDistance = 5;
    bool stock = false, guests = false, kitchen_end = false;
    // Some unfinished rooms have no stock. There the original stores whatever its stack contains.
    stock_column() = stock_row() = guests_end_column() = kitchen_end_row() = 0;
    for (int32_t row = 0; row < rows(); ++row)
        for (int32_t column = 0; column < columns(); ++column) {
            const CellState* const s = cell(column, row)->state.get();
            if (!s) continue;
            const int32_t mark = s->ground.sprite;
            if (!stock && is_stock(mark)) {
                stock = true;
                stock_column() = column - kDistance;
                stock_row() = row - kDistance;
            }
            if (!guests && is_for_guests(mark)) {
                guests = true;
                int32_t end = column;
                while (is_for_guests(cell(end, row)->state->ground.sprite)) ++end;
                guests_end_column() = end + kDistance;
            }
            if (!kitchen_end && is_kitchen(mark) && !is_kitchen(cell(s->number + columns())->state->ground.sprite)) {
                kitchen_end = true;
                kitchen_end_row() = row + kDistance;
            }
        }
}
void Map::redraw_ground(const Rect& part) {
    auto* const copy = static_cast<Rect*>(host().allocate(sizeof(Rect)));
    *copy = part;
    changed_parts().add(copy);
}
void Map::block(const List& cells) {
    const SectionLock lock(path_section());
    for (int32_t i = 0; i < cells.live; ++i) {
        CellState& s = *cells.at<Cell>(i)->state;
        if (s.node == -1) continue;
        s.walkable = 0;
        for (int16_t& l : footpaths()[s.node].links) {
            if (l != -1) footpaths()[l].remove_link(s.node);
            l = -1;
        }
    }
}
void Map::unblock(const List& cells) {
    const SectionLock lock(path_section());
    const auto open = [&](const CellState& s) { return footpaths()[s.node].flags != Node::kClosed; };
    for (int32_t i = 0; i < cells.live; ++i) {
        CellState& s = *cells.at<Cell>(i)->state;
        if (s.node != -1 && open(s)) s.walkable = 1;
    }
    for (int32_t i = 0; i < cells.live; ++i) {
        const CellState& s = *cells.at<Cell>(i)->state;
        if (s.node == -1 || !open(s)) continue;
        for (const int32_t step : around(columns())) {
            const CellState& other = *cell(s.number + step)->state;
            if (other.walkable && open(other)) link(Graph::Footpaths, footpaths()[s.node], footpaths()[other.node]);
        }
    }
}
} // namespace pc2::sim
