// The way from one node to another.
#include "sim/map.h"
#include "sim/host.h"

namespace pc2::sim {
int32_t Map::step_cost(const Node& a, const Node& b) {
    if (!is_room()) return map_distance(a.x, a.y, b.x, b.y);
    // Straight on the screen goes over the corner of a cell and is longer than along its sides.
    constexpr int32_t kOverCorner = 14, kAlongSide = 10;
    return a.x == b.x || a.y == b.y ? kOverCorner : kAlongSide;
}
std::vector<Map::Reached> Map::reach(Graph g, const Node& from) {
    constexpr int32_t kStationCost = 1;         // from any station to any other
    std::vector<Reached> reached(size_t(node_count(g)), Reached{~0u, uint16_t(~0u)});
    std::vector<uint16_t> now{from.index}, next;
    reached[from.index] = {0, 0};
    // In waves: every node that got a shorter way is looked at again in the next one. Where two ways are equally long the first stays,
    // so the order of links and of stations decides.
    while (!now.empty()) {
        next.clear();
        for (const uint16_t i : now) {
            const Node& n = nodes(g)[i];
            const uint32_t distance = reached[i].distance;
            if (n.is_station())
                for (int32_t s = 0; s < stations().live; ++s) {
                    const Node* const other = stations().at<Node>(s);
                    if (other == &n || reached[other->index].distance <= distance + kStationCost) continue;
                    reached[other->index] = {distance + kStationCost, i};
                    next.push_back(other->index);
                }
            for (const int16_t l : n.links) {
                if (l == -1 || reached[size_t(l)].distance <= distance) continue;
                const uint32_t through = distance + uint32_t(step_cost(n, nodes(g)[l]));
                if (reached[size_t(l)].distance <= through) continue;
                reached[size_t(l)] = {through, i};
                next.push_back(uint16_t(l));
            }
        }
        now.swap(next);
    }
    return reached;
}
int32_t Map::distance(const Node& from, const Node& to, uint16_t* path) {
    if (!from.link_count()) return 0;           // not even a station
    const std::vector<Reached> reached = reach(Graph::Footpaths, from);
    if (reached[to.index].distance == ~0u) return 0;
    if (!path) return int32_t(reached[to.index].distance);
    path[0] = to.index;
    path[1] = reached[to.index].previous;
    int32_t count = 2;
    // From a node to itself it follows the way to node 0. Without one the original reads beyond its table.
    while (path[count - 1] != from.index && path[count - 1] != uint16_t(~0u) && count < kLongestPath) {
        path[count] = reached[path[count - 1]].previous;
        ++count;
    }
    return count;
}
bool Map::find_path(const Node& from, const Node& to, Figure& figure, Graph g) {
    if (&from == &to) { figure.path().clear(); return true; }
    if (!from.link_count()) return false;
    const std::vector<Reached> reached = reach(g, from);
    if (reached[to.index].distance == ~0u) return false;
    std::vector<uint16_t> path{to.index};
    do path.push_back(reached[path.back()].previous); while (path.back() != from.index);
    figure.path().clear();
    for (auto i = path.rbegin(); i != path.rend(); ++i) figure.path().add(node(g, *i));
    figure.path_position() = 0;
    return true;
}
bool Map::plan_path(Graph g, Figure& figure, Node& from, Node& to) {
    if (figure.path_position() != Figure::kNoPath || &from == &to) return true;
    if (from.leads_to(to.index)) {
        figure.path_position() = 0;
        figure.path().clear();
        figure.path().add(&from);
        figure.path().add(&to);
        return true;
    }
    host().enter(path_section());
    const bool found = find_path(from, to, figure, g);
    host().leave(path_section());
    return found;
}
} // namespace pc2::sim
