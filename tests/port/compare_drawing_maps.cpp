// The view of the cities and restaurants of a running game, all of it and in parts.
#include "drawing_objects.h"
#include <array>
#include <chrono>
#include <random>
#include "sim/animation.h"
#include "sim/company.h"
#include "sim/figure.h"
#include "sim/lock.h"
#include "sim/picture.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class MapDrawing : public DrawingCompare {
protected:
    static inline addr target, target_pixels, rect;
    static inline int32_t width, height;            // of the view on the screen
    static inline std::vector<sim::Map*> cities, rooms;
    static sim::SpriteLibrary& library() { return ref<sim::SpriteLibrary>(ref<addr>(0x57c5cc)); }

    void open(const char* save) {
        ASSERT_NO_FATAL_FAILURE(load(save));
        ref<uint32_t>(Game::object() + 0x1508) = 1; // paused: people stay where the test has found them
        Game::pause(500);
    }
    static void find_maps() {
        sim::List& maps = library().maps();
        cities.clear();
        rooms.clear();
        for (int32_t i = 0; i < maps.live; ++i) (maps.at<sim::Map>(i)->is_room() ? rooms : cities).push_back(maps.at<sim::Map>(i));
        width = ref<int32_t>(0x571958);
        height = ref<int32_t>(0x57195c);
        target_pixels = memory(uint32_t(width * height * 2));
        target = thiscall(0x539ea0, display);
        thiscall(0x539280, target, {target_pixels, arg(width), arg(height), arg(width * 2)});
        rect = memory(16);
    }
    static void zoom(sim::Map& m, int32_t z) {
        ref<int32_t>(0x571950) = width << z;
        ref<int32_t>(0x571954) = height << z;
        ref<int32_t>(0x580a50) = z;
        thiscall(0x4ea230, to_guest(&library()), {display, arg(width << z), arg(height << z), target, 0, 0});
        thiscall(0x4ed0a0, to_guest(&m));
    }
    static void look_at(sim::Map& m, int32_t x, int32_t y) { thiscall(0x4ed440, to_guest(&m), {arg(x), arg(y)}); }
    static void draw(sim::Map& m) {
        ref<sim::Rect>(rect) = {0, 0, ref<int32_t>(0x571950), ref<int32_t>(0x571954)};
        thiscall(0x4ef9e0, to_guest(&m), {0, 0, 0, rect});
        result(hash(target_pixels, size_t(width) * size_t(height) * 2));
    }
    static void show_all(sim::Map& m) { for (sim::Figure* f = m.figures().get(); f; f = f->next().get()) f->flags() &= ~1; } // see below
    // Moves people and cars, as the running game does. Some are hidden in complete pictures only: for the place where such a figure was, the
    // original adds the leftovers of another one on its stack to the changed area.
    static void move(sim::Map& m, std::minstd_rand& random, bool complete) {
        if (complete) m.changed() = 1;
        for (sim::Figure* f = m.figures().get(); f; f = f->next().get()) {
            sim::AnimationSet& set = *f->animations();
            f->flags() = uint8_t((f->flags() & ~1) | (complete && random() % 4 == 0));
            if (f->animation() < 0 || f->animation() >= set.capacity()) continue;
            sim::Animation& a = set.animations()[f->animation()];
            if (a.sequence == sim::Animation::kFree || random() % 3) continue;
            a.x += int32_t(random() % 41) - 20;
            a.y += int32_t(random() % 21) - 10;
            if (random() % 4 == 0) f->bubble() = uint16_t(random() % 12);
        }
    }
};
} // namespace

TEST_F(MapDrawing, Cities) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        ASSERT_FALSE(cities.empty());
        CompareOptions o;
        o.timeout_ms = 200'000;
        const Comparison c = native.compare([&] {
            std::minstd_rand random(3);
            seed(8);
            for (int32_t z = 0; z < 3; ++z) for (sim::Map* m : cities) {
                zoom(*m, z);
                for (int32_t place = 0; place < 4; ++place) {
                    ref<int32_t>(0x585518) = std::array{255, 165, 130, 60}[size_t(place)]; // daylight
                    look_at(*m, int32_t(random() % 5000), int32_t(random() % 2500));
                    draw(*m);
                    for (int32_t frame = 0; frame < 4; ++frame) { move(*m, random, frame == 2); draw(*m); }
                }
            }
            return result_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, cities.size() * 60);
    });
}

// The new look draws only what is seen of the smaller views. The picture is the same; the buffer behind it is not, so it is emptied at the end.
TEST_F(MapDrawing, OnlySeenLinesOfCities) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        ASSERT_FALSE(cities.empty());
        sim::draw_only_seen_lines(true);
        CompareOptions o;
        o.timeout_ms = 200'000;
        const Comparison c = native.compare([&] {
            std::minstd_rand random(5);
            seed(8);
            for (const int32_t z : {1, 2}) for (sim::Map* m : cities) {
                zoom(*m, z);
                for (int32_t place = 0; place < 6; ++place) {
                    ref<int32_t>(0x585518) = std::array{255, 165, 130, 60}[size_t(place) % 4]; // daylight
                    look_at(*m, int32_t(random() % 5000), int32_t(random() % 2500));
                    draw(*m);
                    for (int32_t frame = 0; frame < 6; ++frame) {
                        move(*m, random, frame == 2);
                        if (frame & 1) m->changed() = 1;    // as the recorder of the new look does before every picture
                        draw(*m);
                    }
                }
                sim::Sprite& buffer = *library().view_buffer();
                std::memset(buffer.data().get(), 0, size_t(buffer.data_bytes()));
            }
            return result_count;
        }, o);
        sim::draw_only_seen_lines(false);
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, cities.size() * 84);
    });
}

TEST_F(MapDrawing, Rooms) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        ASSERT_FALSE(rooms.empty());
        CompareOptions o;
        o.timeout_ms = 200'000;
        const Comparison c = native.compare([&] {
            std::minstd_rand random(3);
            seed(8);
            for (sim::Map* m : rooms) {
                zoom(*m, 0);                        // rooms are never shown smaller: their limits do not know that
                for (int32_t place = 0; place < 4; ++place) {
                    look_at(*m, int32_t(random() % 1500), int32_t(random() % 1000));
                    for (int32_t i = 0; i < m->state_count(); ++i) if (random() % 7 == 0) for (uint8_t& f : m->states()[i].flags) f = uint8_t(random() % 50);
                    draw(*m);
                    for (int32_t frame = 0; frame < 4; ++frame) { move(*m, random, frame == 2); draw(*m); }
                }
            }
            return result_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, rooms.size() * 20);
    });
}

// The functions behind the view, one by one, on the cells of a running game.
TEST_F(MapDrawing, Parts) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        CompareOptions o;
        o.timeout_ms = 200'000;
        o.ignore.emplace_back(0x580a40, 8);         // where the original keeps the corner of a cross while it draws it
        const Comparison c = native.compare([&] {
            seed(8);
            std::minstd_rand random(3);
            ref<int32_t>(0x585518) = 120;
            const auto run = [&](sim::Map& m, int32_t z) {
                const addr map = to_guest(&m);
                zoom(m, z);
                auto& buffer = *library().view_buffer();
                const addr shown = to_guest(buffer.data().get());
                const uint32_t bytes = uint32_t(buffer.data_bytes());
                const auto done = [&] { result(hash(shown, bytes)); };
                std::memset(ptr(shown), 0x33, bytes);
                ref<sim::Rect>(rect) = {0, 0, ref<int32_t>(0x571950), ref<int32_t>(0x571954)};
                thiscall(0x534e20, ref<addr>(0x58072c), {rect});    // everything has changed
                m.canvas() = library().view();
                show_all(m);
                thiscall(0x4ef1c0, map, {0});
                int32_t cells = 0;
                for (int32_t i = 0; i < m.cell_count() && cells < 400; ++i) {
                    sim::Cell& cell = *m.cell(i);
                    if (!cell.state || (cell.state->object.sprite < 0 && !cell.state->figures)) continue;
                    ++cells;
                    const addr at = to_guest(&cell);
                    look_at(m, cell.x - 200, cell.y - 200);
                    m.view_x() = m.wanted_view_x();
                    m.view_y() = m.wanted_view_y();
                    if (cell.state->object.sprite >= 0) {
                        const sim::LibrarySprite& sprite = library().sprites()[cell.state->object.sprite];
                        for (uint32_t part = 1; part <= 3; ++part) thiscall(0x4ee010, map, {part, at, 1});
                        done();
                        thiscall(0x4ede90, map, {at, to_guest(sprite.sprite.get())});
                        thiscall(0x4edee0, map, {at, to_guest(sprite.glow.get())});
                        cell.state->flags[1] = uint8_t(random() % 9);
                        thiscall(0x4edf30, map, {at});
                        done();
                        cell.state->flags[1] = 0;
                        cell.state->marks = m.is_room() ? 40 : int32_t(random() % 128);
                        thiscall(0x4ee370, map, {at, 0});
                        thiscall(0x4ee370, map, {at, 1});
                        done();
                    }
                    if (m.is_room()) {
                        for (uint8_t& f : cell.state->flags) f = uint8_t(random() % 50);
                        thiscall(0x4ee6d0, map, {at});
                    }
                    for (const int32_t way : {-1, 0, 1, 2}) thiscall(0x4ee840, map, {0, at, arg(way), 0});
                    thiscall(0x4ee840, map, {1, at, 0, 0});
                    thiscall(0x4ee840, map, {0, at, 2, 1});
                    done();
                }
                result(uint32_t(cells));
                for (int32_t i = 0; i < 40; ++i) {
                    look_at(m, int32_t(random() % 5000), int32_t(random() % 2500));
                    const int32_t x = m.wanted_view_x(), y = m.wanted_view_y();
                    ref<sim::Rect>(rect) = {x - m.two_cells_wide(), y - m.two_cells_high(), x + m.two_cells_wide_again() + ref<int32_t>(0x571950), y + m.three_cells_high() + ref<int32_t>(0x571954)};
                    thiscall(0x4ed980, map, {rect, out, out + 4, out + 8, out + 12, out + 16});
                    result(hash(out, 20));
                    result(hash(rect, 16));
                }
                for (const int32_t radius : {0, 20, 100, 121, 260, 333, 640})
                    result(thiscall(0x4f3510, map, {0, 0, 900, 900, arg(m.view_x() + 300), arg(m.view_y() + 250), arg(radius), uint32_t(radius) % 8}) & 0xff);
                done();
                for (uint32_t graph = 0; graph < 2; ++graph) {
                    thiscall(0x4edc90, map, {graph});
                    if (m.node_count(sim::Graph(graph)) > 3) thiscall(0x4edbf0, map, {graph, to_guest(&m.nodes(sim::Graph(graph))[3])});
                }
                done();
                thiscall(0x4ea400, to_guest(&library()));
                result(hash(target_pixels, size_t(width) * size_t(height) * 2));
                thiscall(0x534df0, ref<addr>(0x58072c));
                m.changed() = 0;
                thiscall(0x4ef4f0, map);
                m.canvas() = nullptr;
            };
            for (sim::Map* m : cities) for (int32_t z = 0; z < 2; ++z) run(*m, z);
            for (sim::Map* m : rooms) run(*m, 0);
            return result_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 2000u);
    });
}

// What is only seen sometimes: planes with advertising, the ranges of branches, furniture while it is placed, and the graphs.
TEST_F(MapDrawing, Extras) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        sim::Game& game = sim::game();
        sim::AnimationSet& planes = *library().planes();
        for (sim::Map* m : cities) show_all(*m);
        for (sim::Map* m : rooms) show_all(*m);
        for (int32_t i = 0; i < 6; ++i) {
            const addr campaign = memory(0x40);
            ref<uint32_t>(campaign + 4) = 1;
            ref<uint32_t>(campaign + 8) = 1;
            if (!game.company_or_none(i)) continue;
            game.company_or_none(i)->campaigns().add(uint32_t(campaign));
            game.company_or_none(i)->field<int32_t>(0x1e4) = 1; // shows its ranges
        }
        CompareOptions o;
        o.timeout_ms = 200'000;
        o.ignore.emplace_back(0x580a40, 8);         // where the original keeps the corner of a cross while it draws it
        const Comparison c = native.compare([&] {
            seed(8);
            std::minstd_rand random(3);
            for (int32_t z = 0; z < 2; ++z) for (sim::Map* m : cities) {
                zoom(*m, z);
                for (int32_t place = 0; place < 4; ++place) {
                    look_at(*m, int32_t(1000 + random() % 3000), int32_t(500 + random() % 1500));
                    for (int32_t frame = 0; frame < 4; ++frame) {
                        for (int32_t i = 0; i < 6; ++i) {
                            const int32_t plane = library().company_planes()[i];
                            if (plane < 0 || plane >= planes.capacity()) continue;
                            thiscall(0x533aa0, to_guest(&planes), {arg(plane), arg(frame * 2)});
                            planes.animations()[plane].running = 1;
                            planes.animations()[plane].x = m->wanted_view_x() + 80 + i * 70 + frame * 9;
                            planes.animations()[plane].y = m->wanted_view_y() + 90 + i * 40;
                        }
                        m->draws_footpaths() = place == 2;
                        m->draws_roads() = place == 3;
                        draw(*m);
                    }
                }
                m->draws_footpaths() = m->draws_roads() = 0;
            }
            for (sim::Map* m : rooms) {
                zoom(*m, 0);
                m->is_placing() = 1;
                for (int32_t i = 0; i < 12; ++i) {
                    m->ghost_sprite() = int32_t(random() % uint32_t(library().sprite_count()));
                    if (library().sprites()[m->ghost_sprite()].layer != 1) continue;
                    m->ghost()->state->object.sprite = m->ghost_sprite();
                    game.can_be_placed() = i % 4 != 3;
                    game.placed_column() = m->columns() / 2 + i % 5;
                    game.placed_row() = m->rows() / 2 - i % 3;
                    m->draws_footpaths() = i > 8;
                    draw(*m);
                }
                m->is_placing() = m->draws_footpaths() = 0;
            }
            return result_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 40u);
    });
}

// The shadows in the pictures of the cities: all of them, and again in parts.
TEST_F(MapDrawing, Ground) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        const CompareOptions o = other_file_access(false);
        const Comparison c = native.compare([&] {
            for (sim::Map* m : cities) {
                const addr map = to_guest(m);
                sim::Picture& picture = *m->picture();
                const addr data = to_guest(picture.data().get());
                const size_t bytes = size_t(picture.width()) * size_t(picture.height());
                result(hash(data, bytes));
                for (const sim::Rect r : {sim::Rect{700, 600, 1100, 900}, {-300, -200, 400, 300}, {2000, 1000, 3500, 1700}, {4000, 1700, 9000, 9000}}) {
                    ref<sim::Rect>(rect) = r;
                    std::memset(ptr(data), 7, bytes / 3);
                    thiscall(0x4f4400, map, {display, rect});
                    result(hash(data, bytes));
                }
                m->shown() = 1;
                std::memset(m->shades(), 0, sizeof(uint8_t[256][256]));
                thiscall(0x4f4400, map, {display, 0});
                result(hash(data, bytes));
                result(hash(map + 0x15c, 0x10000));

                const addr shadows = call(kNew, {sim::Picture::kBytes}), child = thiscall(0x539ea0, display);
                thiscall(0x537230, shadows, {600, 400, 8});
                thiscall(0x539280, child, {to_guest(ref<sim::Picture>(shadows).data().get()), 600, 400, 600});
                std::memset(ref<sim::Picture>(shadows).data().get(), 255, 600 * 400);
                m->canvas() = ptr<sim::Surface>(child);
                m->view_x() = 900;
                m->view_y() = 700;
                thiscall(0x4f4cf0, map);
                for (int32_t i = 0, drawn = 0; i < library().sprite_count() && drawn < 60; ++i)
                    if (sim::Sprite* const s = library().sprites()[i].shadow.get(); s && ++drawn) thiscall(0x4f4ae0, map, {to_guest(s), arg(drawn * 11 - 90), arg(drawn * 7 - 80)});
                result(hash(to_guest(ref<sim::Picture>(shadows).data().get()), 600 * 400));
                for (const sim::Point p : {sim::Point{900, 700}, {-300, -100}, {10'000, 5000}, {4000, 1900}}) {
                    m->view_x() = p.x;              // the arguments are not used
                    m->view_y() = p.y;
                    thiscall(0x4f4960, map, {1, 1, shadows, map + 0x15c});
                }
                result(hash(data, bytes));
            }
            return result_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, cities.size() * 9);
    });
}

TEST_F(MapDrawing, Animations) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        CompareOptions o;
        o.timeout_ms = 200'000;
        const Comparison c = native.compare([&] {
            std::set<addr> sets;
            for (int32_t kind = 0; kind < 3; ++kind) for (int32_t look = 0; look < 48; ++look) { sets.insert(to_guest(library().people(kind, look).get())); sets.insert(to_guest(library().special_people(kind % 2, look).get())); }
            for (int32_t i = 0; i < 9; ++i) sets.insert(to_guest(library().sets()[i].get()));
            for (int32_t i = 0; i < library().sprite_count(); ++i) for (int32_t k = 0; k < library().animation_count(i); ++k) sets.insert(to_guest(library().animation(i, k)->set.get()));
            sets.erase(0);
            int32_t n = 0;
            uint32_t hits = 0;
            for (const addr set : sets) {
                auto& s = ref<sim::AnimationSet>(set);
                int32_t used = -1;
                for (int32_t i = 0; i < s.capacity(); ++i) if (s.animations()[i].sequence != sim::Animation::kFree) used = i;
                if (used < 0 || !s.frame_count()) continue;
                clip(surface, {23, 17, 214, 171});
                clip(view, {0, 0, 330, 250});
                clear_surface();
                clear_view();
                for (int32_t frame = 0; frame < s.frame_count(); frame += 1 + s.frame_count() / 5) {
                    thiscall(0x534990, set, {arg(used), arg(frame)});
                    const auto number = [](double v) { std::array<uint32_t, 2> w; std::memcpy(w.data(), &v, 8); return w; };
                    const auto x = number(n % 220 - 20.4), y = number(n % 170 - 15.7);
                    thiscall(0x5343d0, set, {surface, arg(used), x[0], x[1], y[0], y[1]});
                    for (int32_t way = -2; way < (s.frame_widths()[frame] <= 128 ? 3 : 0); ++way) thiscall(0x5344e0, set, {view, changed, arg(used), x[0], x[1], y[0], y[1], arg(way), 0x30a0f0});
                    if ((s.flags() & 0x13) == 3 && s.frames()[frame] && s.frame_widths()[frame]) thiscall(0x5346a0, set, {view, changed, arg(used), x[0], x[1], y[0], y[1]});
                    for (int32_t i = 0; i < 12; ++i) {
                        int32_t left = 0, top = 0;
                        s.frame_corner(used, left, top);
                        const double px = s.animations()[used].x + left + (i * 37 + n) % (s.frame_widths()[frame] + 4), py = s.animations()[used].y + top + (i * 23 + n) % (s.frame_heights()[frame] + 4);
                        const uint32_t hit = thiscall(0x534880, set, {arg(used), arg(int32_t(px)), arg(int32_t(py))}) & 0xff;
                        result(hit);
                        hits += hit;
                    }
                    ++n;
                }
                result(surface_hash());
                result(view_hash());
            }
            return hits;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 1000u);
    });
}

TEST_F(MapDrawing, LoadLibrary) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        call(0x406910, {0});                        // the window with the bar that shows the progress. Without the focus nobody draws it
        ref<int32_t>(0x584504) = 0;
        CompareOptions o = other_file_access(false);
        for (const addr variable : {0x574314u, 0x584178u, 0x573ddcu, 0x5841f4u}) o.ignore.emplace_back(variable, 4); // static ones of the window system; the native ones have their own
        const Comparison c = native.compare([&] {
            const uint32_t old_count = uint32_t(library().sprite_count());
            thiscall(0x4e9e30, to_guest(&library()));
            result(library().maps().items ? 1 : 0);
            result(thiscall(0x4ea440, to_guest(&library())));
            result(uint32_t(library().sprite_count()));
            for (int32_t i = 0; i < library().sprite_count(); ++i) {
                const sim::LibrarySprite& s = library().sprites()[i];
                Hash h;
                h.add_bytes(&s, 51);
                for (sim::Sprite* const p : {s.sprite.get(), s.lights.get(), s.shadow.get(), s.glow.get()}) if (h.add(uint32_t(p != nullptr)), p) { h.add_bytes(&p->flags(), 28); h.add_bytes(p->file().get(), std::strlen(p->file().get())); }
                for (int32_t k = 0; k < library().animation_count(i); ++k) { const sim::SpriteAnimation& a = *library().animation(i, k); h.add_bytes(&a, 69); h.add(uint32_t(a.set->frame_count())); }
                result(h.value());
            }
            return old_count;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 1000u);
    });
}

// How long a complete picture takes, in both ways. The numbers depend on what else the computer does, so the test only refuses much more.
// Only on request: other tests that run at the same time would be measured, too.
TEST_F(MapDrawing, Speed) {
    if (!std::getenv("PC2_MEASURE_SPEED")) GTEST_SKIP() << "PC2_MEASURE_SPEED is not set";
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        prepare();
        find_maps();
        const sim::Locked still(sim::game().figures_lock()); // the game itself does not draw meanwhile
        const auto measure = [&](sim::Map& m, int32_t z) {
            zoom(m, z);
            look_at(m, 2000, 1000);
            using clock = std::chrono::steady_clock;
            std::vector<double> times;
            for (int32_t i = 0; i < 30; ++i) {
                m.changed() = 1;
                const auto begin = clock::now();
                draw(m);
                times.push_back(std::chrono::duration<double, std::milli>(clock::now() - begin).count());
            }
            std::ranges::sort(times);
            return std::pair{times.front(), times[times.size() / 2]};
        };
        std::vector<std::tuple<std::string, sim::Map*, int32_t>> views{{"restaurant", rooms.front(), 0}};
        for (int32_t z = 0; z < 3; ++z) views.emplace_back("city, zoom " + std::to_string(z), cities.front(), z);
        std::vector<std::pair<double, double>> original;
        for (const auto& [name, map, z] : views) original.push_back(measure(*map, z));
        native.use();
        for (size_t i = 0; i < views.size(); ++i) {
            const auto& [name, map, z] = views[i];
            const auto now = measure(*map, z);
            sim::draw_only_seen_lines(true);
            const auto seen = measure(*map, z);
            sim::draw_only_seen_lines(false);
            std::printf("%s: original %.2f ms (median %.2f), native %.2f ms (median %.2f), only seen lines %.2f ms (median %.2f)\n", name.c_str(), original[i].first,
                original[i].second, now.first, now.second, seen.first, seen.second);
            EXPECT_LT(now.first, 1.5 * original[i].first) << name;
        }
        double load = 0;
        getloadavg(&load, 1);
        std::printf("load %.0f\n", load);
    });
}
