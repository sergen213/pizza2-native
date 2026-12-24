#include "map_objects.h"
#include <sys/mman.h>
#include "sim/furniture.h"
#include "sim/restaurant.h"

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
using sim::Graph;
namespace {
class MapRoomsCompare : public MapCompare {};
constexpr Graph kGraphs[] = {Graph::Roads, Graph::Footpaths};
constexpr guest::addr kListVtable = 0x55c2ec;
void seed(uint32_t v) { sim::host().random_state() = v; }
// Restaurants are found by the pointer to their map, so that the test needs no other class.
sim::Restaurant* restaurant_of(const sim::Map* map) {
    std::vector<uint8_t> resident(1);
    for (uint64_t page = guest::addr(at(map)) & ~0xfffffffu; page < 0x40000000u; page += 0x1000) {
        if (mincore(guest::ptr(guest::addr(page)), 0x1000, resident.data()) != 0 || !(resident[0] & 1)) continue;
        for (uint32_t i = 0; i < 0x1000; i += 4) {
            const guest::addr a = guest::addr(page) + i, r = a - 0x14e0;
            if (ref<uint32_t>(a) == at(map) && (r & 15) == 0 && ref<uint32_t>(r + 0x1500) == kListVtable && ref<uint32_t>(r + 0x16f8) == kListVtable) return guest::ptr<sim::Restaurant>(r);
        }
    }
    return nullptr;
}
void destroy(sim::List* l) { thiscall(ref<uint32_t>(ref<uint32_t>(at(l))), at(l), {1}); }
uint32_t hash_of(sim::List* l) { Hash h; h << l->live; for (int32_t i = 0; i < l->live; ++i) h << l->find(i); destroy(l); return h.value; }
} // namespace

TEST_F(MapRoomsCompare, Nodes) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        const guest::addr out = guest::alloc(16);
        for (sim::Map* m : all_maps()) for (const Graph g : kGraphs) {
            const guest::addr map = at(m);
            const uint32_t graph = uint32_t(g);
            const int32_t count = m->node_count(g);
            if (count < 2) continue;
            const auto nth = [&](int32_t i) -> sim::Node& { return *m->node(g, i * 37 % count); };
            for (int32_t i = 0; i < count; ++i) {
                sim::Node& n = *m->node(g, i);
                ASSERT_EQ(thiscall(0x4f0cc0, map, {graph, arg(i)}), at(&n));
                ASSERT_EQ(guest::call(0x4edbd0, {at(&n)}), uint32_t(n.link_count()));
                ASSERT_EQ(thiscall(0x4f0c60, map, {graph, n.id}), at(m->node_with_id(g, n.id)));
                ASSERT_EQ(thiscall(0x4f0bd0, map, {graph, arg(n.x - m->view_x()), arg(n.y - m->view_y() + i % 2)}), at(m->node_at(g, n.x - m->view_x(), n.y - m->view_y() + i % 2)));
                for (int32_t k = 0; k < 4; ++k) { ASSERT_EQ(thiscall(0x4f1450, map, {graph, at(&n), at(&nth(i + k))}) != 0, n.leads_to(nth(i + k).index)); }
                ASSERT_EQ(thiscall(0x4ed500, map, {at(&n), at(&nth(i))}), uint32_t(m->step_cost(n, nth(i))));
            }
            ASSERT_EQ(thiscall(0x4f0cc0, map, {graph, arg(-1)}), at(m->node(g, -1)));
            ASSERT_EQ(thiscall(0x4f0c60, map, {graph, 0xffff}), at(m->node_with_id(g, 0xffff)));
            ASSERT_EQ(thiscall(0x4f1250, map, {graph}), uint32_t(m->node_count(g)));
            std::vector<sim::Point> places;             // of cells, in the view; some of them twice
            for (int32_t i = 0; places.size() < 24; i += 911) if (const sim::Cell& c = *m->cell(i % m->cell_count()); c.state) {
                const sim::Point p = m->middle(c);
                places.push_back({p.x - m->view_x(), p.y - m->view_y()});
                if (places.size() % 5 == 0) places.push_back(places[places.size() / 2]);
            }
            expect_same("new nodes", [&] {
                Hash h;
                for (size_t i = 0; i < places.size(); ++i) {
                    if (i % 7 == 0) m->chosen_node() = nullptr;
                    if (i % 3 == 0) h << thiscall(0x4f0e30, map, {graph, arg(places[i].x), arg(places[i].y)});
                    h << thiscall(0x4f0d00, map, {graph, arg(places[i].x), arg(places[i].y), i % 2 ? out : 0}) << (i % 2 ? ref<uint32_t>(out) : 0u);
                }
                m->node_count(g) -= 3;
                h << thiscall(0x4f1070, map, {graph, arg(places[0].x), arg(places[0].y)});
                return h.value;
            }, [&] {
                Hash h;
                for (size_t i = 0; i < places.size(); ++i) {
                    if (i % 7 == 0) m->chosen_node() = nullptr;
                    if (i % 3 == 0) h << at(m->add_node(g, places[i].x, places[i].y));
                    bool existed = false;
                    h << at(m->choose_node(g, places[i].x, places[i].y, i % 2 ? &existed : nullptr)) << uint32_t(existed);
                    if (i % 2) ref<uint32_t>(out) = existed;
                }
                m->node_count(g) -= 3;
                h << at(m->append_node(g, places[0].x, places[0].y));
                return h.value;
            });
            expect_same("links", [&] {
                for (int32_t i = 0; i < 3000; ++i) thiscall(0x4f0ab0, map, {graph, nth(i).index, nth(i * 7 + i / 50).index});
                for (int32_t i = 0; i < 1500; ++i) guest::call(0x4f0960, {graph, at(&nth(i)), at(m->node(g, (nth(i).index + 1 + i % 3) % count)), 1});
                for (int32_t i = 0; i < 500; ++i) { sim::Node& n = nth(i); if (n.links[0] != -1) guest::call(0x4f08e0, {graph, at(&n), at(m->node(g, n.links[0]))}); }
                return 0u;
            }, [&] {
                for (int32_t i = 0; i < 3000; ++i) m->link(g, nth(i), nth(i * 7 + i / 50));
                for (int32_t i = 0; i < 1500; ++i) m->link(g, nth(i), *m->node(g, (nth(i).index + 1 + i % 3) % count));
                for (int32_t i = 0; i < 500; ++i) { sim::Node& n = nth(i); if (n.links[0] != -1) { sim::Node& b = *m->node(g, n.links[0]); n.remove_link(b.index); b.remove_link(n.index); } }
                return 0u;
            });
            expect_same("random nodes and flags", [&] {
                Hash h;
                seed(5);
                for (int32_t i = 0; i < 300; ++i) h << thiscall(0x4f1280, map, {graph}) << thiscall(0x4f12c0, map, {graph, 0, 0});
                for (int32_t i = 0; i < count; i += 3) m->node(g, i)->flags = 7;
                for (int32_t i = 0; i < count; i += 5) std::ranges::fill(m->node(g, i)->links, int16_t(-1));
                thiscall(0x4edb70, map, {graph});
                thiscall(0x4f4ed0, map);
                return h.value;
            }, [&] {
                Hash h;
                seed(5);
                for (int32_t i = 0; i < 300; ++i) h << at(m->random_node(g)) << at(m->random_plain_node(g));
                for (int32_t i = 0; i < count; i += 3) m->node(g, i)->flags = 7;
                for (int32_t i = 0; i < count; i += 5) std::ranges::fill(m->node(g, i)->links, int16_t(-1));
                m->open_nodes(g);
                m->close_isolated_nodes();
                return h.value;
            });
        }
    });
}

TEST_F(MapRoomsCompare, DoorsOfHouses) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        sim::Map& m = *all_maps().front();
        ASSERT_FALSE(m.is_room());
        std::mt19937 engine(21);
        const guest::addr list = guest::alloc(sizeof(sim::List));
        for (int round = 0; round < 10; ++round) {
            struct Door { int32_t x, y, side; };
            std::vector<Door> doors;
            while (doors.size() < 12) {                 // cells near a footpath, as houses are
                const sim::Node& n = *m.node(Graph::Footpaths, int32_t(engine() % uint32_t(m.footpath_count())));
                const sim::Cell* c = m.cell_at(n.x + int32_t(engine() % 500) - 250, n.y + int32_t(engine() % 300) - 150, sim::Map::From::Map);
                if (!c || !c->state) continue;
                const sim::Point p = m.middle(*c);
                doors.push_back({p.x - m.view_x(), p.y - m.view_y(), int32_t(engine() % 4)});
            }
            expect_same("doors", [&] {
                Hash h;
                thiscall(0x4013a0, list, {0});
                for (const Door& d : doors) { h << thiscall(0x4f3ec0, at(&m), {arg(d.x), arg(d.y), arg(d.side)}); thiscall(0x4f12e0, at(&m), {list, at(m.node(Graph::Footpaths, d.x & 255)), 9, arg(150)}); }
                return h.value;
            }, [&] {
                Hash h;
                auto& l = ref<sim::List>(list);
                l.create(0);
                for (const Door& d : doors) { h << at(m.connect_door(d.x, d.y, d.side)); m.nodes_near(l, *m.node(Graph::Footpaths, d.x & 255), 9, 150); }
                return h.value;
            });
        }
    });
}

TEST_F(MapRoomsCompare, RoomsAndFurniture) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        int rooms = 0, pieces = 0, staff = 0;
        for (sim::Map* m : all_maps()) {
            if (!m->is_room()) continue;
            sim::Restaurant* const r = restaurant_of(m);
            if (!r) continue;
            ++rooms;
            const guest::addr map = at(m), restaurant = at(r);
            const int32_t count = r->furniture().live;
            pieces += count;
            staff += r->staff().live;
            const auto piece = [&](int32_t i) -> sim::Furniture& { return *r->furniture().at<sim::Furniture>(i); };
            const auto disturb = [&] {                  // so that every rule has something to do
                for (int32_t i = 0; i < m->cell_count(); i += 3) if (sim::CellState* s = m->cell(i)->state.get()) { s->marks = 9; if (i % 4 == 0 && s->object.sprite == -1) s->object.sprite = -2; }
                m->footpaths()[5].links[0] = 77;
                m->stock_column() = m->stock_row() = m->guests_end_column() = m->kitchen_end_row() = 1234;
            };
            expect_same("build", [&] {
                disturb();
                thiscall(0x4f2e50, map, {restaurant, 0});
                thiscall(0x4f3b70, map);
                thiscall(0x4f3200, map, {restaurant});
                thiscall(0x4f4ed0, map);
                thiscall(0x4f37d0, map, {1, 1, 0});
                return 0u;
            }, [&] {
                disturb();
                m->mark_furniture(*r);
                m->find_room_corners();
                m->mark_furniture(*r);
                m->build_footpaths();
                m->close_isolated_nodes();
                m->find_special_places(true, true, false);
                return 0u;
            });
            expect_same("furniture on cells", [&] {
                Hash h;
                for (int32_t i = 0; i < count; ++i) {
                    sim::Furniture& f = piece(i);
                    const guest::addr p = at(&f);
                    h << uint8_t(thiscall(0x4e5df0, p)) << uint8_t(thiscall(0x4e5e10, p)) << thiscall(0x4e5ff0, p);
                    h << hash_of(guest::ptr<sim::List>(thiscall(0x4f2ac0, map, {at(f.type_of()), arg(f.column()), arg(f.row())})));
                    auto* const cells = guest::ptr<sim::List>(thiscall(0x4f2b60, map, {p, 0}));
                    if (i % 2) thiscall(0x4f2fc0, map, {1, at(cells)});
                    if (i % 3) thiscall(0x4f2fc0, map, {0, at(cells)});
                    h << hash_of(cells);
                }
                return h.value;
            }, [&] {
                Hash h;
                for (int32_t i = 0; i < count; ++i) {
                    sim::Furniture& f = piece(i);
                    h << f.kind() << f.group() << f.grade();
                    h << hash_of(m->cells_under(*f.type_of(), f.column(), f.row()));
                    sim::List* const cells = m->cells_under(f);
                    if (i % 2) m->block(*cells);
                    if (i % 3) m->unblock(*cells);
                    h << hash_of(cells);
                }
                return h.value;
            });
            for (const int32_t chosen : {-1, 1}) expect_same("break and repair", [&] {
                if (chosen >= 0 && chosen < count) ref<uint32_t>(Game::object() + 0x220) = at(&piece(chosen));
                for (int32_t i = 0; i < count; ++i) {
                    const guest::addr p = at(&piece(i));
                    if (i % 4) thiscall(0x4e6170, p, {restaurant});
                    if (i % 5 == 0) thiscall(0x4e6170, p, {restaurant});
                    if (i % 3) thiscall(0x4e6020, p, {map});
                    if (piece(i).tile() > 0 && m->cell(piece(i).tile())->state) thiscall(0x4e6340, p, {map});
                    if (i % 7 == 0) thiscall(0x4e6300, p, {0x1234});
                }
                return 0u;
            }, [&] {
                if (chosen >= 0 && chosen < count) ref<uint32_t>(Game::object() + 0x220) = at(&piece(chosen));
                for (int32_t i = 0; i < count; ++i) {
                    if (i % 4) piece(i).break_down(*r);
                    if (i % 5 == 0) piece(i).break_down(*r);
                    if (i % 3) piece(i).repair(*m);
                    if (piece(i).tile() > 0 && m->cell(piece(i).tile())->state) piece(i).redraw(*m);
                    if (i % 7 == 0) piece(i).set_condition(uint8_t(0x1234));
                }
                return 0u;
            });
            for (const uint32_t s : {1u, 77u, 4711u}) expect_same("random places", [&] {
                Hash h;
                seed(s);
                for (int i = 0; i < 60; ++i) {
                    h << thiscall(0x4f3a90, map) << thiscall(0x4f3ad0, map) << thiscall(0x4f4f20, map, {1}) << thiscall(0x4f4f20, map, {2});
                    if (m->kitchen()) h << thiscall(0x4f3ce0, map, {restaurant});
                }
                return h.value;
            }, [&] {
                Hash h;
                seed(s);
                for (int i = 0; i < 60; ++i) {
                    h << at(m->random_entrance()) << at(m->random_exit()) << at(m->random_place(sim::Map::Place::Outside)) << at(m->random_place(sim::Map::Place::BehindGuests));
                    if (m->kitchen()) h << at(m->random_kitchen_cell(*r));
                }
                return h.value;
            });
        }
        std::printf("%d rooms, %d pieces of furniture, %d employees\n", rooms, pieces, staff);
        EXPECT_GT(rooms, 0);
        EXPECT_GT(pieces, 10);
    });
}
