#include "map_objects.h"

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
namespace {
class MapCellsCompare : public MapCompare {};
int32_t between(std::mt19937& engine, int32_t low, int32_t high) { return low + int32_t(engine() % uint32_t(high - low + 1)); }
} // namespace

TEST_F(MapCellsCompare, FindingCells) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        const guest::addr out = guest::alloc(16);
        for (sim::Map* m : all_maps()) {
            std::mt19937 engine(9);
            const guest::addr map = at(m);
            const int32_t width = m->cell_width() * m->columns(), height = m->cell_height() * m->rows();
            int found = 0;
            // Everywhere on the map and a little outside, where the original reads cells that do not exist.
            for (int i = 0; i < 40'000; ++i) {
                const bool on_map = i % 2, even = i % 3 == 0;
                const int32_t margin = i % 10 ? 0 : 3 * m->cell_width();
                int32_t x = between(engine, -margin, width + margin), y = between(engine, -margin, height + margin);
                if (!on_map) { x -= m->view_x(); y -= m->view_y(); }
                const guest::addr original = thiscall(0x4ed5a0, map, {arg(x), arg(y), on_map, even});
                const sim::Cell* native = m->cell_at(x, y, on_map ? sim::Map::From::Map : sim::Map::From::View, even);
                ASSERT_EQ(original, at(native)) << m->columns() << " columns: " << x << ", " << y << (on_map ? " on the map" : " in the view") << (even ? ", even" : "");
                found += native != nullptr;
            }
            EXPECT_GT(found, 10'000);
            for (int i = 0; i < 20'000; ++i) {
                const int32_t column = between(engine, -2, m->columns() + 1), row = between(engine, -2, m->rows() + 1);
                sim::Cell* const c = m->cell(column, row);
                ASSERT_EQ(thiscall(0x4ef4b0, map, {arg(column), arg(row)}), at(c));
                if (!c) continue;
                const int32_t number = row * m->columns() + column;
                const sim::Point middle = m->middle(*c);
                thiscall(0x4f34c0, map, {at(c), out, out + 4});
                ASSERT_EQ(ref<int32_t>(out), middle.x); ASSERT_EQ(ref<int32_t>(out + 4), middle.y);
                thiscall(0x4f34f0, map, {arg(number), out, out + 4});
                ASSERT_EQ(ref<int32_t>(out), middle.x); ASSERT_EQ(ref<int32_t>(out + 4), middle.y);
                if (!c->state) continue;
                for (int32_t side = -1; side < 10; ++side) ASSERT_EQ(thiscall(0x4f3e10, map, {at(c), arg(side)}), at(m->neighbour(c, sim::Side(side)))) << side;
                ref<int32_t>(out + 12) = 18 + i % 8;
                ASSERT_EQ(thiscall(0x4ee640, map, {out, arg(number)}), at(m->beside_seat(number, 18 + i % 8)));
                if (sim::Cell* const near = m->cell_at(middle.x, middle.y, sim::Map::From::Map); near && near->state) {
                    thiscall(0x4f4e90, map, {arg(middle.x), arg(middle.y), out, out + 4, 1});
                    ASSERT_EQ(ref<int32_t>(out), near->state->number % m->columns()); ASSERT_EQ(ref<int32_t>(out + 4), near->state->number / m->columns());
                }
            }
        }
        for (int32_t sprite = -3; sprite < 2500; ++sprite) {
            ASSERT_EQ(guest::call(0x4f29d0, {arg(sprite)}) != 0, sim::is_floor(sprite)) << sprite;
            ASSERT_EQ(guest::call(0x4f2a20, {arg(sprite)}) != 0, sim::can_walk_over(sprite)) << sprite;
            ASSERT_EQ((guest::call(0x4f2a60, {arg(sprite)}) & 0xff) != 0, sim::is_kitchen(sprite)) << sprite;
            ASSERT_EQ(guest::call(0x4f2a80, {arg(sprite)}) != 0, sim::is_stock(sprite)) << sprite;
            ASSERT_EQ(guest::call(0x4f2aa0, {arg(sprite)}) != 0, sim::is_for_guests(sprite)) << sprite;
        }
        std::mt19937 engine(2);
        const guest::addr figure = guest::alloc(0x7c);
        for (int32_t i = 0; i < 24; ++i) {
            ref<int32_t>(figure + 0xc) = i;
            ASSERT_EQ(guest::call(0x4f1d90, {figure}), uint32_t(sim::side_of(ref<sim::Figure>(figure).heading())));
        }
        for (int i = 0; i < 2000; ++i) {
            const int32_t a = between(engine, -9000, 9000), b = between(engine, -9000, 9000), c = between(engine, -9000, 9000), d = between(engine, -9000, 9000);
            ASSERT_EQ(guest::call(0x4ed570, {arg(a), arg(b), arg(c), arg(d)}), uint32_t(sim::map_distance(a, b, c, d)));
        }
    });
}

TEST_F(MapCellsCompare, PlacesOfPictures) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        const guest::addr out = guest::alloc(16);
        for (sim::Map* m : all_maps()) {
            const guest::addr map = at(m);
            std::mt19937 engine(4);
            for (int32_t i = -3; i < 2503; ++i) {
                sim::Sprite* const s = library().sprite(i);
                ASSERT_EQ(thiscall(0x4eab50, at(&library()), {arg(i)}), at(s));
                ASSERT_EQ(uint32_t(library().present_index(i < 2500 ? i : 0)), thiscall(0x4eaa10, at(&library()), {arg(i < 2500 ? i : 0)}));
                if (i < 2500) { ASSERT_EQ(thiscall(0x4eac00, at(&library()), {arg(i)}), uint32_t(library().animation_count(i))); }
                for (int32_t k = 0; i < 2500 && k < 3; ++k) { ASSERT_EQ(thiscall(0x4eac30, at(&library()), {arg(i), arg(k)}), at(library().animation(i, k))); }
                const sim::Cell& c = *m->cell(int32_t(engine() % uint32_t(m->cell_count())));
                if (s) {
                    thiscall(0x4ed780, map, {at(&c), at(s), out, out + 4});
                    const sim::Point p = m->place_in_view(c, *s);
                    ASSERT_EQ(ref<int32_t>(out), p.x) << i; ASSERT_EQ(ref<int32_t>(out + 4), p.y) << i;
                }
                if (const sim::SpriteAnimation* a = i < 2500 ? library().animation(i, 0) : nullptr) {
                    thiscall(0x4ed810, map, {at(&c), at(a->set.get()), out, out + 4});
                    const sim::Point p = m->place_in_view(c, *a->set);
                    ASSERT_EQ(ref<int32_t>(out), p.x) << i; ASSERT_EQ(ref<int32_t>(out + 4), p.y) << i;
                }
            }
            expect_same("sizes, sprites and ghost", [&] {
                Hash h;
                for (int32_t i = 0; i < m->cell_count(); ++i) {
                    if (!m->cell(i)->state) continue;
                    h << thiscall(0x4ed880, map, {at(m->cell(i)), out, out + 4}) << ref<uint32_t>(out) << ref<uint32_t>(out + 4);
                    thiscall(0x4ed330, map, {at(m->cell(i)), arg(i % 2400), arg(i % 3 - 1)});
                    h << guest::call(0x4f3b10, {at(m->cell(i)), uint32_t(i % 2)});
                }
                for (int32_t i = 0; !m->cell(i)->state; ++i) if (m->cell(i + 1)->state) { m->ghost_sprite() = 77; thiscall(0x4ed930, map, {at(m->cell(i + 1))}); }
                return h.value;
            }, [&] {
                Hash h;
                for (int32_t i = 0; i < m->cell_count(); ++i) {
                    if (!m->cell(i)->state) continue;
                    sim::Size size;
                    const uint32_t sprite = at(m->largest_sprite(*m->cell(i), size));
                    ref<sim::Size>(out) = size;
                    h << sprite << size.width << size.height;
                    m->put_sprite(*m->cell(i), i % 2400, i % 3 - 1);
                    h << uint32_t(m->cell(i)->state->layer(i % 2).sprite);
                }
                for (int32_t i = 0; !m->cell(i)->state; ++i) if (m->cell(i + 1)->state) { m->ghost_sprite() = 77; m->set_ghost(*m->cell(i + 1)); }
                return h.value;
            });
        }
    });
}

TEST_F(MapCellsCompare, View) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        for (sim::Map* m : all_maps()) {
            const guest::addr map = at(m);
            std::mt19937 engine(6);
            std::vector<sim::Point> places;
            for (int i = 0; i < 500; ++i) places.push_back({between(engine, -3000, 12'000), between(engine, -3000, 7000)});
            for (const uint32_t page : {1u, 2u}) {
                const auto prepare = [&] { ref<uint32_t>(Game::object() + 0x2da0) = page; };
                expect_same("view", [&] {
                    Hash h;
                    prepare();
                    thiscall(0x4eae00, map);
                    for (const sim::Point p : places) h << thiscall(0x4ed440, map, {arg(p.x), arg(p.y)});
                    m->two_cells_high() = m->two_cells_wide() = m->two_cells_wide_again() = m->three_cells_high() = 0;
                    library().nothing() = library().taken() = nullptr;
                    thiscall(0x4ed010, map);
                    thiscall(0x4ed040, map);
                    return h.value;
                }, [&] {
                    Hash h;
                    prepare();
                    m->set_view_margins();
                    for (const sim::Point p : places) h << uint32_t(m->move_view(p.x, p.y));
                    m->two_cells_high() = m->two_cells_wide() = m->two_cells_wide_again() = m->three_cells_high() = 0;
                    library().nothing() = library().taken() = nullptr;
                    m->set_cell_sizes();
                    m->choose_empty_sprites();
                    return h.value;
                });
            }
            // Loading has done this already. Give all cells a state again, with different limits.
            for (const int32_t closer : {0, 700}) {
                const auto prepare = [&] {
                    auto* const all = static_cast<sim::CellState*>(sim::host().allocate(uint32_t(m->cell_count()) * sizeof(sim::CellState)));
                    for (int32_t i = 0; i < m->cell_count(); ++i) {
                        std::memset(static_cast<void*>(&all[i]), i & 0xff, sizeof all[i]);
                        all[i].number = i;
                        m->cell(i)->state = &all[i];
                    }
                    m->view_min_x() += closer;
                    m->view_min_y() += closer / 2;
                };
                expect_same("hidden cells", [&] { prepare(); thiscall(0x4eae60, map); return 0u; },
                            [&] { prepare(); m->drop_hidden_cells({ref<int32_t>(0x571960), ref<int32_t>(0x571964)}); return 0u; });
            }
        }
    });
}
