#include "map_objects.h"
#include <set>

using namespace pc2;
using namespace pc2::live;
using guest::thiscall;
namespace {
class MapAnimationCompare : public MapCompare {};
std::vector<Moving> sample(std::vector<Moving> from, size_t n, std::mt19937& engine) {
    std::ranges::shuffle(from, engine);
    from.resize(std::min(from.size(), n));
    return from;
}
void words(double v, uint32_t (&out)[2]) { std::memcpy(out, &v, 8); }
} // namespace

// Every animation of the maps gets a state that is due for some steps, then both sides move it.
TEST_F(MapAnimationCompare, Time) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        std::mt19937 engine(3);
        const std::vector<Moving> some = sample(all_animations(), 600, engine);
        ASSERT_GT(some.size(), 100u);
        const guest::addr x = guest::alloc(24), y = x + 8, arrived = x + 16;
        for (int round = 0; round < 12; ++round) {
            struct Input { Moving m; int32_t sequence; uint32_t late; int32_t steps_left; double target_x, target_y; int32_t segment; };
            std::vector<Input> inputs;
            for (const Moving& m : some)
                inputs.push_back({m, int32_t(engine() % uint32_t(m.set->sequence_count())), uint32_t(engine() % (round < 6 ? 400 : 5000)), int32_t(engine() % 3),
                                  double(int(engine() % 200) - 100), double(int(engine() % 200) - 100), int32_t(engine() % 20) - 2});
            const auto prepare = [](const Input& i) {
                sim::Animation& a = i.m.set->animations()[i.m.index];
                a.next_step = kFrozenMs - i.late;
                a.steps_left = int16_t(i.steps_left);
                a.target_x = a.x + i.target_x; a.target_y = a.y + i.target_y;
            };
            expect_same("start, preview, advance", [&] {
                Hash h;
                for (const Input& i : inputs) {
                    const guest::addr set = at(i.m.set);
                    ref<double>(x) = ref<double>(y) = 0; // stays for a place that is not used
                    h << bool(uint8_t(thiscall(0x533aa0, set, {arg(i.m.index), arg(round % 3 ? i.sequence : -1)})));
                    prepare(i);
                    ref<uint32_t>(arrived) = 0;
                    if (round % 2) i.m.set->animations()[i.m.index].timed = 1;
                    thiscall(0x534c90, set, {arg(i.m.index), kFrozenMs, x, y, arrived});
                    h << ref<double>(x) << ref<double>(y) << (ref<uint32_t>(arrived) != 0);
                    thiscall(0x534250, set, {arg(i.m.index), kFrozenMs, x, y, arrived});
                    h << ref<double>(x) << ref<double>(y) << (ref<uint32_t>(arrived) != 0);
                    prepare(i);
                    h << thiscall(0x534150, set, {arg(i.m.index)});
                    if (i.segment % 3 == 0) h << thiscall(0x533af0, set, {arg(i.m.index), arg(i.segment), uint32_t(i.segment == 0)});
                    if (i.segment % 4 == 0) thiscall(0x533a70, set, {arg(i.m.index)});
                    if (i.segment % 5 == 0) thiscall(0x533c60, set, {arg(i.m.index)});
                    prepare(i);
                    h << thiscall(0x5341c0, set, {arg(i.m.index), x, y}) << ref<double>(x) << ref<double>(y);
                }
                return h.value;
            }, [&] {
                Hash h;
                for (const Input& i : inputs) {
                    sim::AnimationSet& set = *i.m.set;
                    sim::AnimationSet::Position p{};
                    ref<double>(x) = ref<double>(y) = 0;
                    bool there = false;
                    h << set.start(i.m.index, round % 3 ? i.sequence : -1);
                    prepare(i);
                    if (round % 2) set.animations()[i.m.index].timed = 1;
                    set.preview(i.m.index, kFrozenMs, p, there);
                    h << p.x << p.y << there;
                    set.advance(i.m.index, kFrozenMs, &p, &there);
                    h << p.x << p.y << there;
                    ref<double>(x) = p.x; ref<double>(y) = p.y; ref<uint32_t>(arrived) = there;
                    prepare(i);
                    h << uint32_t(set.advance(i.m.index, kFrozenMs));
                    if (i.segment % 3 == 0) h << uint32_t(set.start_segment(i.m.index, i.segment, i.segment == 0));
                    if (i.segment % 4 == 0) set.stop(i.m.index);
                    if (i.segment % 5 == 0) set.restart_clock(i.m.index);
                    prepare(i);
                    h << uint32_t(set.advance(i.m.index, kFrozenMs, &p));
                    ref<double>(x) = p.x; ref<double>(y) = p.y;
                    h << p.x << p.y;
                }
                return h.value;
            });
        }
    });
}

TEST_F(MapAnimationCompare, PlacesAndFields) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        std::mt19937 engine(5);
        std::vector<Moving> some = sample(all_animations(), 400, engine);
        ASSERT_GT(some.size(), 100u);
        const size_t valid = some.size();
        for (size_t i = 0; i < valid; i += 7) { some.push_back({some[i].set, -1}); some.push_back({some[i].set, some[i].set->capacity()}); }
        const guest::addr out = guest::alloc(64);
        const auto o = [&](int i) { return out + uint32_t(i) * 8; };
        expect_same("fields", [&] {
            Hash h;
            for (size_t n = 0; n < some.size(); ++n) {
                const auto [s, i] = some[n];
                const guest::addr set = at(s);
                const auto clear = [&] { std::memset(guest::ptr(out), 0, 64); };
                const auto keep = [&](bool r) { h << r; for (int k = 0; k < 16; ++k) h << ref<uint32_t>(out + uint32_t(k) * 4); clear(); };
                uint32_t a[2], b[2];
                words(n * 1.75 - 30, a); words(-0.5 * double(n), b);
                clear();
                keep(uint8_t(thiscall(0x533560, set, {arg(i), o(0), o(1)})));
                keep(uint8_t(thiscall(0x5335b0, set, {arg(i), a[0], a[1], b[0], b[1]})));
                if (n % 2) keep(thiscall(0x534320, set, {arg(i), a[0], a[1], b[0], b[1]}));
                keep(thiscall(0x534370, set, {arg(i), o(0), o(1)}));
                if (n % 5 == 0) keep(thiscall(0x5342e0, set, {arg(i), arg(int(n) - 70), arg(int(n) * 3)}));
                thiscall(0x534830, set, {arg(i), o(0), o(1)}); keep(true);
                ref<int32_t>(o(0)) = int(n) * 3 - 200; ref<int32_t>(o(1)) = int(n);
                thiscall(0x534790, set, {arg(i), o(0), o(1)}); keep(true);
                h << thiscall(0x534960, set, {arg(i)});
                h << thiscall(0x534a80, set, {arg(i)});
                thiscall(0x534990, set, {arg(i), arg(int(n % 90) - 2)});
                if (n >= valid) { if (n % 2) thiscall(0x533a50, set, {arg(i)}); continue; }
                thiscall(0x534060, set, {arg(i), o(0), o(1), o(2), o(3)}); keep(true);
                thiscall(0x5340d0, set, {arg(i), o(0), o(1)}); keep(true);
                if (n % 3 == 0) thiscall(0x534c30, set, {arg(i), a[0], a[1]});
                if (n % 4 == 0) thiscall(0x534bc0, set, {arg(i), arg(int(n % 60) - 3)});
                if (n % 11 == 0) thiscall(0x533a50, set, {arg(i)});
            }
            return h.value;
        }, [&] {
            Hash h;
            for (size_t n = 0; n < some.size(); ++n) {
                const auto [s, i] = some[n];
                sim::AnimationSet& set = *s;
                const auto clear = [&] { std::memset(guest::ptr(out), 0, 64); };
                const auto keep = [&](bool r) { h << r; for (int k = 0; k < 16; ++k) h << ref<uint32_t>(out + uint32_t(k) * 4); clear(); };
                const double a = n * 1.75 - 30, b = -0.5 * double(n);
                auto& x = ref<int32_t>(o(0)); auto& y = ref<int32_t>(o(1));
                clear();
                keep(set.any_position(i, x, y));
                keep(set.set_target(i, a, b));
                if (n % 2) keep(set.set_position(i, a, b));
                keep(set.position(i, x, y));
                if (n % 5 == 0) keep(set.set_position(i, int(n) - 70, int(n) * 3));
                if (set.valid(i)) { const auto t = set.target(i); ref<double>(o(0)) = t.x; ref<double>(o(1)) = t.y; }
                keep(true);
                x = int(n) * 3 - 200; y = int(n);
                set.add_frame_corner(i, x, y); keep(true);
                h << set.frame(i);
                h << set.named_sequence(i);
                set.set_frame(i, int(n % 90) - 2);
                if (n >= valid) { if (n % 2) set.remove(i); continue; }
                const auto box = set.frame_box(i);
                x = box.width; y = box.height; ref<int32_t>(o(2)) = box.left; ref<int32_t>(o(3)) = box.top; keep(true);
                set.frame_corner(i, x, y); keep(true);
                if (n % 3 == 0) set.set_speed(i, a);
                if (n % 4 == 0) set.set_sequence(i, int(n % 60) - 3);
                if (n % 11 == 0) set.remove(i);
            }
            return h.value;
        });
    });
}

TEST_F(MapAnimationCompare, SetsOfAnimations) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([&] {
        std::set<sim::AnimationSet*> sets;
        for (int32_t i = 0; i < 2467; ++i) for (int32_t k = 0; k < library().animation_count(i); ++k) sets.insert(library().animation(i, k)->set.get());
        for (int32_t kind = 0; kind < 4; ++kind) for (int32_t look = 0; look < 48; ++look)
            if (const auto s = library().people(kind, look); s && at(s.get()) > guest::addr(0x1000000) && s->capacity() < 5000 && s->frame_count() < 5000) sets.insert(s.get());
        ASSERT_GT(sets.size(), 40u);
        const guest::addr out = guest::alloc(16);
        expect_same("bounds", [&] {
            Hash h;
            for (auto* s : sets) for (int twice = 0; twice < 2; ++twice) {
                if (!twice) s->bounds_left() = -999;
                thiscall(0x5336f0, at(s), {out, out + 4, out + 8, out + 12});
                for (uint32_t i = 0; i < 4; ++i) h << ref<int32_t>(out + i * 4);
            }
            return h.value;
        }, [&] {
            Hash h;
            for (auto* s : sets) for (int twice = 0; twice < 2; ++twice) {
                if (!twice) s->bounds_left() = -999;
                const auto b = s->bounds();
                const int32_t v[] = {b.width, b.height, b.left, b.top};
                std::memcpy(guest::ptr(out), v, 16);
                for (const int32_t i : v) h << i;
            }
            return h.value;
        });
        // Free places, more than there are, and a wanted place far behind the end.
        expect_same("add", [&] {
            Hash h;
            for (auto* s : sets) { for (int i = 0; i < 30; ++i) h << thiscall(0x5338c0, at(s), {arg(-1)}); h << thiscall(0x5338c0, at(s), {uint32_t(s->capacity()) + 7}) << thiscall(0x5338c0, at(s), {2}); }
            return h.value;
        }, [&] {
            Hash h;
            for (auto* s : sets) { for (int i = 0; i < 30; ++i) h << uint32_t(s->add(-1)); h << uint32_t(s->add(s->capacity() + 7)) << uint32_t(s->add(2)); }
            return h.value;
        });
        int loaded = 0;
        for (auto* s : sets) {
            if (!s->loads_late() || ++loaded > 12) continue;
            expect_same("frames", [&] { thiscall(0x5334d0, at(s)); thiscall(0x5334d0, at(s)); return 0u; }, [&] { s->drop_frames(); s->drop_frames(); return 0u; });
            expect_same("frames again", [&] { thiscall(0x5334d0, at(s)); thiscall(0x533400, at(s)); thiscall(0x533400, at(s)); return 0u; },
                                        [&] { s->drop_frames(); s->load_frames(); s->load_frames(); return 0u; });
        }
        EXPECT_GT(loaded, 5);
        // Files from before version 1
        const guest::addr from = guest::alloc(0x98), to = guest::alloc(0x98);
        std::mt19937 engine(8);
        for (int i = 0; i < 20; ++i) {
            for (uint32_t k = 0; k < 0x98; ++k) { ref<uint8_t>(from + k) = uint8_t(engine()); ref<uint8_t>(to + k) = 0x55; }
            std::snprintf(guest::ptr<char>(from), 16, "SEQUENCE%d", i);
            auto& old = ref<sim::OldSequence>(from);
            old.frames_per_ms = double(engine() % 40) / 1000.0 + 0.0004;
            old.segments[i % 6].there_and_back = 1;
            old.step_x = i * 0.1; old.step_y = -i; old.offset_x = 3; old.offset_y = 1e9;
            expect_same("old record", [&] { guest::call(0x533310, {from, to}); return 0u; }, [&] { sim::convert_sequence(old, ref<sim::Sequence>(to)); return 0u; });
        }
    });
}

TEST_F(MapAnimationCompare, ChangedArea) {
    on_guest([&] {
        std::mt19937 engine(11);
        for (const int spans : {15, 4, 2}) {
            const guest::addr area = guest::alloc(0x18), rect = guest::alloc(16);
            std::vector<sim::Rect> rects;
            for (int i = 0; i < 1200; ++i) {
                const int32_t x = int32_t(engine() % 900) - 50, y = int32_t(engine() % 140) - 20;
                rects.push_back({x, y, x + int32_t(engine() % (i % 3 ? 40 : 200)) - 3, y + int32_t(engine() % 50) - 3});
            }
            rects.insert(rects.end(), {{-10, -10, 2000, 2000}, {700, 5, 900, 6}, {850, 5, 900, 6}, {0, 100, 10, 300}});
            for (const size_t n : {size_t(3), size_t(40), size_t(300), rects.size()})
                expect_same("spans", [&] {
                    thiscall(0x534d60, area, {800, 100, uint32_t(spans)});
                    for (size_t i = 0; i < n; ++i) { ref<sim::Rect>(rect) = rects[i]; thiscall(0x534e20, area, {rect}); }
                    if (n == 40) thiscall(0x534df0, area);
                    return 0u;
                }, [&] {
                    auto& a = ref<sim::ChangedArea>(area);
                    a.vtable() = 0x55c810;
                    a.create(800, 100, spans);
                    for (size_t i = 0; i < n; ++i) { ref<sim::Rect>(rect) = rects[i]; a.add(rects[i]); }
                    if (n == 40) a.clear();
                    return 0u;
                });
        }
    });
}
