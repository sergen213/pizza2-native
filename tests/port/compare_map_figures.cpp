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
