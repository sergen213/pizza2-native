#include "map_objects.h"

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
using sim::Graph;
namespace {
class MapFiguresCompare : public MapCompare {};
// Written before every step and never read by anybody: whether a figure moves, and the time.
const CompareOptions kUnread{{{0x580a58, 8}}};

// Both sides walk for some time. Figures without a path get one in between, in both copies the same.
template <class Move> uint32_t walk(uint32_t seed, int calls, uint32_t step_ms, Move move) {
    std::mt19937 engine(seed);
    sim::host().random_state() = seed;
    const auto maps = all_maps();
    // The time stands still in the copies, so the figures' clocks run backwards instead.
    for (sim::Map* m : maps) for (sim::Figure* f : figures_of(*m)) f->animations()->animations()[f->animation()].timed = 0;
    for (int i = 0; i < calls; ++i) {
        for (sim::Map* m : maps) for (sim::Figure* f : figures_of(*m)) {
            const Graph g = f->is_car() ? Graph::Roads : Graph::Footpaths;
            if (f->path_position() == sim::Figure::kNoPath && m->node_count(g) > 1 && engine() % 4 == 0) {
                sim::Node* const from = f->node() ? f->node().get() : m->node(g, int32_t(engine() % uint32_t(m->node_count(g))));
                m->plan_path(g, *f, *from, *m->node(g, int32_t(engine() % uint32_t(m->node_count(g)))));
            }
            sim::AnimationSet& set = *f->animations();
            if (set.valid(f->animation())) set.animations()[f->animation()].next_step -= step_ms;
        }
        for (sim::Map* m : maps) move(*m, i);
    }
    return 0;
}
} // namespace

TEST_F(MapFiguresCompare, WalkingAndDriving) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        size_t figures = 0;
        for (sim::Map* m : all_maps()) figures += figures_of(*m).size();
        std::printf("%zu figures\n", figures);
        ASSERT_GT(figures, 50u);
        struct Run { uint32_t seed; int calls; uint32_t step_ms; };
        for (const Run r : {Run{1, 1, 16}, Run{1, 40, 83}, Run{2, 300, 83}, Run{3, 1200, 200}, Run{4, 60, 5000}}) {
            CompareOptions o = kUnread;
            o.timeout_ms = 120'000;
            expect_same(std::format("walk {}", r.calls), [&] { return walk(r.seed, r.calls, r.step_ms, [](sim::Map& m, int) { thiscall(0x4f26f0, at(&m)); }); },
                        [&] { return walk(r.seed, r.calls, r.step_ms, [](sim::Map& m, int) { m.move_figures(); }); }, o);
        }
        expect_effect("walk", [&] { return walk(2, 300, 83, [](sim::Map& m, int) { m.move_figures(); }); });
    });
}

TEST_F(MapFiguresCompare, Traffic) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        sim::Map& m = *all_maps().front();
        const guest::addr map = at(&m);
        const std::vector<sim::Figure*> figures = figures_of(m);
        ASSERT_GT(figures.size(), 50u);
        for (uint32_t round = 0; round < 8; ++round) {
            // Any mixture of cars, people, claims and waiting around every figure.
            const auto prepare = [&](sim::Figure& f, std::mt19937& engine, int32_t& x, int32_t& y) {
                sim::AnimationSet& set = *f.animations();
                x = y = 0;
                set.position(f.animation(), x, y);
                const int32_t wx = f.is_car() ? 160 : m.feet_x(), wy = f.is_car() ? 208 : m.feet_y();
                sim::Cell* const here = m.cell_at(x + wx, y + wy, sim::Map::From::Map);
                if (!here || here >= m.cell(m.cell_count()) || !here->state || !set.valid(f.animation())) return false;
                f.sequence() = f.first_sequence() + int32_t(engine() % 8);
                sim::Cell* const next = m.neighbour(here, sim::side_of(f.heading()));
                if (!next || !next->state) return false;
                for (sim::Cell* c : {here, next}) {
                    c->state->cars = int32_t(engine() % 4) - 1;
                    c->state->people = int32_t(engine() % 3) / 2;
                    c->state->claimed = int32_t(engine() % 2);
                }
                const auto one_of = [&] { const uint32_t d = uint32_t(engine() % 4); return d == 0 ? here->state->number : d == 1 ? next->state->number : -1; };
                for (int32_t* const n : {&f.cell(), &f.next_cell(), &f.awaited_cell(), &f.awaited_next_cell(), &f.claimed_cell(), &f.claimed_next_cell(), &f.blocked_cell(), &f.blocked_next_cell()}) *n = one_of();
                f.times_waited() = int32_t(engine() % 3) * 100 + int32_t(engine() % 2);
                f.waiting_side() = int32_t(engine() % 3) - 1;
                if (f.is_car() && !f.car()) f.times_waited() = 0;
                // Here the original has a fault: see WhoHasArrivedDoesNotGoOn.
                if (f.path_position() == sim::Figure::kNoPath) f.awaited_cell() = f.awaited_next_cell() = f.blocked_cell() = f.blocked_next_cell() = -1;
                return true;
            };
            const auto each = [&](auto&& act) {
                Hash h;
                std::mt19937 engine(round * 100 + 7);
                sim::host().random_state() = round + 1;
                for (sim::Figure* f : figures) {
                    int32_t x, y;
                    if (!prepare(*f, engine, x, y)) continue;
                    h << uint32_t(act(*f, x, y, engine() % 6));
                }
                return h.value;
            };
            expect_same("traffic", [&] {
                return each([&](sim::Figure& f, int32_t x, int32_t y, uint32_t what) -> uint32_t {
                    switch (what) {
                    case 0: return thiscall(0x4f1b60, map, {at(&f)});
                    case 1: return thiscall(0x4f1e10, map, {at(&f), arg(x), arg(y)});
                    case 2: thiscall(0x4f2020, map, {at(&f), arg(x), arg(y)}); return 0;
                    case 3: thiscall(0x4f1f70, map, {at(&f)}); return 0;
                    case 4: thiscall(0x4f5ae0, map, {at(&f)}); return 0;
                    default: return thiscall(0x4ef0c0, map, {at(&f)});
                    }
                });
            }, [&] {
                return each([&](sim::Figure& f, int32_t x, int32_t y, uint32_t what) -> uint32_t {
                    switch (what) {
                    case 0: return m.must_wait(f);
                    case 1: return m.way_is_blocked(f, x, y);
                    case 2: m.enter_cells(f, x, y); return 0;
                    case 3: m.leave_cells(f); return 0;
                    case 4: m.give_up_claims(f); return 0;
                    default: return uint32_t(m.baseline(f));
                    }
                });
            });
        }
    });
}

// Somebody, or a car, arrived in the moment in which the way became free. The original starts them again although they have no way any more; long_play found
// that they then leave the map, where the original crashes. In all four ways of waiting; a person has only the first two.
TEST_F(MapFiguresCompare, WhoHasArrivedDoesNotGoOn) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        sim::Map& m = *all_maps().front();
        int people = 0, cars = 0;
        for (sim::Figure* const f : figures_of(m)) {
            sim::AnimationSet& set = *f->animations();
            if (!set.valid(f->animation())) continue;
            int32_t x = 0, y = 0;
            set.position(f->animation(), x, y);
            sim::Cell* const here = m.cell_at(x + (f->is_car() ? 160 : m.feet_x()), y + (f->is_car() ? 208 : m.feet_y()), sim::Map::From::Map);
            if (!here || !here->state) continue;
            f->path_position() = sim::Figure::kNoPath;
            for (int32_t* const what : {&f->awaited_cell(), &f->awaited_next_cell(), &f->blocked_cell(), &f->blocked_next_cell()}) {
                if (!f->is_car() && what == &f->blocked_cell()) break;
                const auto goes_on = [&](auto&& must_wait) {
                    f->stop();
                    f->sequence() = f->times_waited() = 0;
                    f->waiting_side() = 0;
                    here->state->cars = here->state->people = here->state->claimed = 0;
                    f->awaited_cell() = f->awaited_next_cell() = f->blocked_cell() = f->blocked_next_cell() = -1;
                    *what = here->state->number;
                    must_wait();
                    EXPECT_EQ(f->waiting_side(), -1);
                    return f->moves();
                };
                EXPECT_TRUE(goes_on([&] { thiscall(0x4f1b60, at(&m), {at(f)}); })) << "the original, car " << f->is_car();
                EXPECT_FALSE(goes_on([&] { m.must_wait(*f); })) << "car " << f->is_car();
            }
            ++(f->is_car() ? cars : people);
        }
        EXPECT_GT(people, 0);
        EXPECT_GT(cars, 0);
        std::printf("%d people, %d cars\n", people, cars);
    });
}

TEST_F(MapFiguresCompare, ListsOfFigures) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        for (sim::Map* m : all_maps()) {
            const guest::addr map = at(m);
            const auto figures = figures_of(*m);
            if (figures.size() < 4) continue;
            std::vector<sim::Cell*> cells;
            for (int32_t i = 0; cells.size() < 9; ++i) if (m->cell(i)->state) cells.push_back(m->cell(i));
            expect_same("lists", [&] {
                Hash h;
                for (size_t i = 0; i < figures.size(); ++i) thiscall(0x4ef110, map, {at(cells[i % cells.size()]), at(figures[i])});
                thiscall(0x4f13b0, map);
                for (size_t i = 0; i < figures.size(); i += 2) h << thiscall(0x4f13d0, map, {at(figures[i])}) << thiscall(0x4f13d0, map, {at(figures[i])});
                for (size_t i = 0; i < figures.size(); i += 2) thiscall(0x4f1370, map, {at(figures[i])});
                for (sim::Figure* f : figures) h << thiscall(0x4f13d0, map, {at(f)});
                h << thiscall(0x4f13d0, map, {at(figures[0])});
                thiscall(0x4f1370, map, {at(figures[1])});
                return h.value;
            }, [&] {
                Hash h;
                for (size_t i = 0; i < figures.size(); ++i) m->put_in_drawing_order(*cells[i % cells.size()], *figures[i]);
                m->restart_clocks();
                for (size_t i = 0; i < figures.size(); i += 2) h << uint32_t(m->remove_figure(*figures[i])) << uint32_t(m->remove_figure(*figures[i]));
                for (size_t i = 0; i < figures.size(); i += 2) m->add_figure(*figures[i]);
                for (sim::Figure* f : figures) h << uint32_t(m->remove_figure(*f));
                h << uint32_t(m->remove_figure(*figures[0]));
                m->add_figure(*figures[1]);
                return h.value;
            });
        }
    });
}

// All planes with advertising, from every side, at every edge.
TEST_F(MapFiguresCompare, Planes) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        sim::Map& m = *all_maps().front();
        std::mt19937 engine(31);
        for (int round = 0; round < 40; ++round) {
            const uint32_t seed = uint32_t(engine());
            const auto prepare = [&] {
                std::mt19937 dice(seed);
                sim::host().random_state() = 9;
                m.restart_clocks();
                sim::AnimationSet& set = *library().planes();
                for (int32_t i = 0; i < 6; ++i) {
                    int32_t& plane = library().company_planes()[i];
                    if (plane < 0 || plane >= set.capacity()) plane = set.add(-1);
                    set.restart_clock(plane);
                    set.start(plane, int32_t(dice() % 4) * 2);
                    const double left = m.view_min_x(), right = m.view_max_x() + ref<int32_t>(0x571958), top = m.view_min_y(), bottom = m.view_max_y() + ref<int32_t>(0x57195c);
                    const uint32_t x = dice() % 5, y = dice() % 5;
                    set.set_position(plane, x == 0 ? left - 900 : x == 1 ? right + 40 : x == 2 ? left - 30 : (left + right) / 2, y == 0 ? top - 900 : y == 1 ? bottom + 40 : y == 2 ? top - 20 : (top + bottom) / 2);
                    const bool exists = ref<uint32_t>(Game::object() + 0x200 + uint32_t(i) * 4);  // companies without a place in the game have no planes
                    ref<int32_t>(Game::object() + 0x36c + uint32_t(i) * 4) = round % 6 == 5 || !exists ? -1 : 1 + int32_t(dice() % 4);
                }
            };
            expect_same("planes", [&] { prepare(); thiscall(0x4f26f0, at(&m)); return 0u; }, [&] { prepare(); m.move_figures(); return 0u; }, kUnread);
        }
    });
}

// The same calls as elsewhere, but as the rest of the game makes them: through the addresses of the original.
TEST_F(MapFiguresCompare, CallsFromTheGame) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        const guest::addr library_at = at(&library()), buffer = guest::alloc(1024), rect = guest::alloc(16);
        ref<sim::Rect>(rect) = {1, 2, 30, 40};
        for (const uint32_t paused : {0u, 1u}) {
            const auto prepare = [&] { ref<uint32_t>(Game::object() + 0x1508) = paused; for (sim::Map* m : all_maps()) m->restart_clocks(); };
            expect_same("all maps", [&] { prepare(); thiscall(0x4ead00, library_at); thiscall(0x4ead50, library_at); return 0u; },
                        [&] { prepare(); for (sim::Map* m : all_maps()) { if (!paused) m->move_figures(); } for (sim::Map* m : all_maps()) m->restart_clocks(); return 0u; }, kUnread);
        }
        for (sim::Map* m : all_maps()) for (const Graph g : {Graph::Roads, Graph::Footpaths}) {
            const int32_t count = m->node_count(g);
            const auto figures = figures_of(*m);
            if (count < 2 || figures.empty()) continue;
            const guest::addr map = at(m);
            const auto nth = [&](int32_t i) { return m->node(g, int32_t(uint32_t(i) * 7919u % uint32_t(count))); };
            expect_same("paths and cells", [&] {
                Hash h;
                for (int32_t i = 1; i < 250; ++i) {
                    sim::Figure& f = *figures[size_t(i) % figures.size()];
                    f.path_position() = i % 5 ? -1 : 3;
                    h << thiscall(i % 2 ? 0x4f1ab0 : 0x4f1750, map, i % 2 ? std::initializer_list<uint32_t>{uint32_t(g), at(&f), at(nth(i)), at(nth(i * i))} : std::initializer_list<uint32_t>{at(nth(i)), at(nth(i * i)), at(&f), uint32_t(g)});
                    if (g == Graph::Footpaths) h << thiscall(0x4f14a0, map, {at(nth(i)), at(nth(i + 3)), i % 3 ? buffer : 0});
                    h << thiscall(0x4ed5a0, map, {arg(nth(i)->x), arg(nth(i)->y), 1, uint32_t(i % 2)});
                    thiscall(0x4f43c0, map, {rect});
                }
                return h.value;
            }, [&] {
                Hash h;
                for (int32_t i = 1; i < 250; ++i) {
                    sim::Figure& f = *figures[size_t(i) % figures.size()];
                    f.path_position() = i % 5 ? -1 : 3;
                    h << uint32_t(i % 2 ? m->plan_path(g, f, *nth(i), *nth(i * i)) : m->find_path(*nth(i), *nth(i * i), f, g));
                    if (g == Graph::Footpaths) h << uint32_t(m->distance(*nth(i), *nth(i + 3), i % 3 ? guest::ptr<uint16_t>(buffer) : nullptr));
                    h << at(m->cell_at(nth(i)->x, nth(i)->y, sim::Map::From::Map, i % 2));
                    m->redraw_ground(ref<sim::Rect>(rect));
                }
                return h.value;
            });
        }
        sim::Map& city = *all_maps().front();
        expect_same("starts of cars", [&] {
            Hash h;
            for (int32_t i = 0; i < city.road_count(); ++i) {
                city.cell(city.roads()[i].cell)->state->claimed = i % 3 == 0;
                h << thiscall(0x4f5cd0, at(&city), {at(&city.roads()[i])});
            }
            return h.value;
        }, [&] {
            Hash h;
            for (int32_t i = 0; i < city.road_count(); ++i) {
                city.cell(city.roads()[i].cell)->state->claimed = i % 3 == 0;
                h << uint32_t(city.car_can_start(city.roads()[i]));
            }
            return h.value;
        });
        // Real roads end in few directions. Here the way goes on in every one, and a car claims its first two cells there.
        const auto claims = [&](auto claim) {
            Hash h;
            const std::vector<sim::Figure*> figures = figures_of(city);
            sim::Figure& car = **std::ranges::find_if(figures, [](sim::Figure* f) { return f->is_car(); });
            int tried = 0;
            for (int32_t i = 0; i < city.road_count() && tried < 6; ++i) {
                sim::Node& start = city.roads()[i];
                const int32_t column = start.cell % city.columns(), row = start.cell / city.columns();
                if (start.link_count() != 1 || column < 2 || row < 2 || column > city.columns() - 3 || row > city.rows() - 3) continue;
                ++tried;
                sim::Node& next = city.roads()[*std::ranges::find_if(start.links, [](int16_t l) { return l != -1; })];
                for (int32_t dy = -1; dy <= 1; ++dy) for (int32_t dx = -1; dx <= 1; ++dx) for (const int busy : {0, 1}) {
                    if (!dx && !dy) continue;
                    next.x = start.x + dx * 40;
                    next.y = start.y + dy * 20;
                    for (int32_t c = 0; c < city.cell_count(); ++c) if (sim::CellState* const s = city.cell(c)->state.get()) s->claimed = 0;
                    if (busy) city.cell(car.claimed_next_cell())->state->claimed = 1;       // the one that was found before: it is refused
                    else car.claimed_cell() = car.claimed_next_cell() = -1;
                    claim(start, car);
                    h << uint32_t(car.claimed_cell()) << uint32_t(car.claimed_next_cell()) << uint32_t(car.blocked_cell());
                }
            }
            h << uint32_t(tried);
            return h.value;
        };
        expect_same("first cells of cars", [&] { return claims([&](sim::Node& n, sim::Figure& f) { thiscall(0x4f5d40, at(&city), {at(&n), at(&f)}); }); },
                    [&] { return claims([&](sim::Node& n, sim::Figure& f) { city.claim_start(n, f); }); });
        expect_effect("first cells of cars", [&] { return claims([&](sim::Node& n, sim::Figure& f) { city.claim_start(n, f); }); });
        int ends = 0;
        for (int32_t i = 0; i < city.road_count(); ++i) ends += city.car_can_start(city.roads()[i]);
        EXPECT_GT(ends, 0);
        for (int32_t group = -1; group < 3; ++group) for (int32_t kind = 0; kind < 4; ++kind) for (int32_t look = 0; look < 48; ++look)
            ASSERT_EQ(thiscall(0x4ead90, library_at, {arg(group), arg(kind), arg(look)}), at(library().figure_set(group, kind, look)));
    });
}
