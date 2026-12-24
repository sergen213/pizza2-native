#include "map_objects.h"

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
using sim::Graph;
namespace {
class MapPathsCompare : public MapCompare {};
constexpr Graph kGraphs[] = {Graph::Roads, Graph::Footpaths};

// The node lists that both finders give for one pair, or nothing when they agree.
std::string difference(sim::Map& m, Graph g, int32_t from, int32_t to, sim::Figure& figure, guest::addr buffer, int& unreachable, int& longest) {
    const guest::addr map = at(&m);
    sim::Node *const a = m.node(g, from), *const b = m.node(g, to);
    const auto name = std::format("{} columns, graph {}, {} to {}", m.columns(), int(g), from, to);
    const auto take = [&](bool found) {
        std::vector<int32_t> path{found, figure.path_position(), figure.path().count};
        for (int32_t i = 0; i < figure.path().count; ++i) path.push_back(figure.path().at(i)->index);
        return path;
    };
    const auto clean = [&] { figure.path().clear(); figure.path_position() = sim::Figure::kNoPath; };
    clean();
    const auto original = take(thiscall(0x4f1ab0, map, {uint32_t(g), at(&figure), at(a), at(b)}));
    clean();
    const auto native = take(m.plan_path(g, figure, *a, *b));
    if (original != native) return name + ": different paths";
    clean();
    const auto original_search = take(thiscall(0x4f1750, map, {at(a), at(b), at(&figure), uint32_t(g)}));
    clean();
    const auto native_search = take(m.find_path(*a, *b, figure, g));
    if (original_search != native_search) return name + ": different search results";
    unreachable += !native[0];
    longest = std::max(longest, native[2]);
    if (g != Graph::Footpaths) return "";
    if (thiscall(0x4f14a0, map, {at(a), at(b), 0}) != uint32_t(m.distance(*a, *b, nullptr))) return name + ": different distances";
    if (from == to) return "";
    uint16_t path[sim::Map::kLongestPath];
    const int32_t count = m.distance(*a, *b, path);
    if (thiscall(0x4f14a0, map, {at(a), at(b), buffer}) != uint32_t(count) || std::memcmp(guest::ptr(buffer), path, size_t(count) * 2) != 0) return name + ": different node lists";
    return "";
}
sim::Figure& new_figure() {
    auto& f = guest::ref<sim::Figure>(guest::alloc(0x7c));
    f.path().create();
    return f;
}
void compare_ways(int& maps) {
    sim::Figure& figure = new_figure();
    const guest::addr buffer = guest::alloc(2 * sim::Map::kLongestPath + 64);
    for (sim::Map* m : all_maps()) for (const Graph g : kGraphs) {
        const int32_t count = m->node_count(g);
        if (count < 2) continue;
        ++maps;
        std::mt19937 engine{uint32_t(maps)};
        const auto any = [&] { return int32_t(engine() % uint32_t(count)); };
        int unreachable = 0, longest = 0, pairs = 0;
        std::vector<std::pair<int32_t, int32_t>> wanted;
        for (int i = 0; i < 1500; ++i) wanted.emplace_back(any(), any());
        for (int32_t i = 0; i < count && wanted.size() < 2200; i += std::max(1, count / 100)) { // the same node, neighbours, isolated nodes
            wanted.emplace_back(i, i);
            for (const int16_t l : m->node(g, i)->links) if (l != -1) wanted.emplace_back(i, l);
        }
        for (int32_t i = 0, isolated = 0; i < count && isolated < 40; ++i)
            if (!m->node(g, i)->link_count()) { ++isolated; wanted.emplace_back(any(), i); wanted.emplace_back(i, any()); }
        for (const auto [from, to] : wanted) {
            const std::string d = difference(*m, g, from, to, figure, buffer, unreachable, longest);
            ASSERT_EQ(d, "");
            ++pairs;
        }
        std::printf("%d columns, graph %d: %d nodes, %d pairs, %d unreachable, longest path %d\n", m->columns(), int(g), count, pairs, unreachable, longest);
        EXPECT_GT(longest, 5);
    }
}
} // namespace

// One session loads one game.
TEST_F(MapPathsCompare, Berlin) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    int graphs = 0;
    on_guest([&] { compare_ways(graphs); });
    EXPECT_GE(graphs, 3);                       // roads and footpaths of the city, and a room
}
TEST_F(MapPathsCompare, London) {
    ASSERT_NO_FATAL_FAILURE(load("campaign-london.piz"));
    int graphs = 0;
    on_guest([&] { compare_ways(graphs); });
    EXPECT_GE(graphs, 2);
}
