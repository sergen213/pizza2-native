// The view of the cities and restaurants of a running game, all of it and in parts.
#include "drawing_objects.h"
#include <random>
#include "sim/animation.h"
#include "sim/figure.h"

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
    // Moves people and cars, as the running game does. Some are hidden in complete pictures only: for the place where such a figure was, the
    // original adds the leftovers of another one on its stack to the changed area.
    static void move(sim::Map& m, std::minstd_rand& random, bool complete) {
        if (complete) m.changed() = 1;
        for (sim::Figure* f = m.figures().get(); f; f = f->next().get()) {
            sim::AnimationSet& set = *f->animations();
            f->field_10() = uint8_t((f->field_10() & ~1) | (complete && random() % 4 == 0));
            if (f->animation() < 0 || f->animation() >= set.capacity()) continue;
            sim::Animation& a = set.animations()[f->animation()];
            if (a.sequence == sim::Animation::kFree || random() % 3) continue;
            a.x += int32_t(random() % 41) - 20;
            a.y += int32_t(random() % 21) - 10;
            if (random() % 4 == 0) f->field_08() = uint16_t(random() % 12);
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
