// Every sprite of the game's archives, drawn in all ways; and the tables behind it.
#include "drawing_objects.h"
#include "sim/mixing.h"
#include "sim/sprite.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class SpriteCompare : public DrawingCompare {
protected:
    static addr load(File f, bool late) {
        const addr s = call(kNew, {sim::Sprite::kBytes});
        thiscall(0x53c7f0, s, {display, f.archives, f.name, out, late, 0, 0});
        return s;
    }
    static void destroy(addr object) { thiscall(ref<addr>(ref<addr>(object)), object, {1}); }
    // Places relative to the edges of the clip, so that every edge cuts something off, and one where all is visible if it is small enough.
    static std::vector<sim::Point> places(sim::Size s, sim::Rect clip) {
        const int32_t x = clip.left + 40, y = clip.top + 30;
        return {{x, y}, {clip.left - s.width / 2, y}, {clip.right - s.width / 3 - 1, y + 7}, {x + 3, clip.top - s.height / 2}, {x + 6, clip.bottom - s.height / 3 - 1},
                {clip.left - 3, clip.top - 3}, {clip.right - s.width + 3, clip.bottom - s.height + 3}, {clip.left - s.width - 2, y}, {x, clip.bottom + 1}};
    }
    static std::vector<File> all_sprites() {
        auto found = files(".spr");
        EXPECT_GT(found.size(), 1000u);
        return found;
    }
    static sim::Size size_of(addr s) { thiscall(0x53d090, s, {out + 8, out + 12}); return ref<sim::Size>(out + 8); }
};
constexpr sim::Rect kWhole{0, 0, 330, 250}, kPart{23, 17, 214, 171}, kSmall{100, 80, 131, 97};
} // namespace

TEST_F(SpriteCompare, MixingTable) {
    const auto* const table = ptr<int32_t>(0x584518);
    for (size_t level = 0; level < 16; ++level)
        for (int32_t d = -31; d <= 31; ++d) ASSERT_EQ(sim::kPartOfDifference[level][size_t(d + 31)], table[level * 64 + size_t(d + 31)]) << level << " " << d;
}

TEST_F(SpriteCompare, DrawAll) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const auto names = all_sprites();
        CompareOptions o;
        o.timeout_ms = 240'000;
        const Comparison c = native.compare([&] {
            uint32_t shown = 0;
            for (const File& name : names) {
                const addr s = load(name, false);
                result(ref<uint32_t>(out));
                if (ref<uint32_t>(out)) continue;
                const sim::Size size = size_of(s);
                clear_surface();
                const uint32_t before = surface_hash();
                for (const sim::Rect& r : {kWhole, kPart, kSmall}) {
                    clip(surface, r);
                    clear_surface();
                    for (const sim::Point& p : places(size, r)) thiscall(0x53d570, s, {surface, arg(p.x), arg(p.y)});
                    const uint32_t after = surface_hash();
                    shown += after != before;
                    result(after);
                }
                destroy(s);
            }
            return shown;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 2 * names.size());
        std::cout << names.size() << " sprites\n";
    });
}

TEST_F(SpriteCompare, DrawAllInView) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const auto names = all_sprites();
        CompareOptions o;
        o.timeout_ms = 240'000;
        const Comparison c = native.compare([&] {
            uint32_t shown = 0;
            clear_view();
            const uint32_t before = view_hash();
            const auto done = [&] { const uint32_t h = view_hash(); shown += h != before; result(h); clear_view(); };
            int32_t light = 0;
            for (const File& name : names) {
                const addr s = load(name, true);
                if (ref<uint32_t>(out)) { result(ref<uint32_t>(out)); continue; }
                const sim::Size size = size_of(s);
                auto& sprite = ref<sim::Sprite>(s);
                for (const sim::Rect& r : {kWhole, kPart, kSmall}) {
                    clip(view, r);
                    for (const sim::Point& p : places(size, r)) thiscall(0x53d600, s, {view, changed, arg(p.x), arg(p.y), arg(light = (light + 41) & 255)});
                    done();
                }
                thiscall(0x53d600, s, {view, changed, 30, 30, arg(-1)});    // by daylight
                done();
                clip(view, kPart);
                const addr data = to_guest(sprite.data().get()), colours = to_guest(sprite.colours().get());
                if (sprite.bits_per_pixel() == 8 && (sprite.flags() & 0x13) == 3 && size.width > 0) // lights always have runs; the original never ends for an empty picture
                    for (const sim::Point& p : places(size, kPart)) thiscall(0x53d650, s, {view, changed, arg(p.x), arg(p.y)});
                done();
                if (sprite.bits_per_pixel() == 8 && (sprite.flags() & 0x13) == 3 && size.width <= 128) // as figures are; the original has memory for 128 columns
                    for (int32_t mode = -2; mode <= 2; ++mode) {
                        for (const sim::Point& p : places(size, kPart)) thiscall(0x53b8f0, s, {view, data, colours, arg(p.x), arg(p.y), arg(mode), 0x30a0f0});
                        done();
                    }
                destroy(s);
            }
            return shown;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 5 * names.size());
    });
}

// Turned copies, single pixels, files and the rest.
TEST_F(SpriteCompare, HandleAll) {
    replace(0x54fb27, [](guest::Call& c) {          // fwrite
        const auto* const p = ptr<uint8_t>(c.args[0]);
        Stream::bytes.insert(Stream::bytes.end(), p, p + c.args[1] * c.args[2]);
        c.r.eax = c.args[2];
    }, 0);
    on_guest([&] {
        const Installed native(install);
        prepare();
        const auto names = all_sprites();
        const addr mask = memory(800 * 600);
        for (int32_t i = 0; i < 800 * 600; ++i) ref<uint8_t>(mask + uint32_t(i)) = i / 800 < 300 ? 1 + i % 200 : i % 97 ? 9 : 255;
        const CompareOptions o = other_file_access(true); // the original converts colours in a copy
        const Comparison c = native.compare([&] {
            uint32_t turned = 0;
            size_t index = 0;
            for (const File& name : names) {
                const addr s = load(name, index++ % 2);
                if (ref<uint32_t>(out)) continue;
                auto& sprite = ref<sim::Sprite>(s);
                Hash h;
                for (const addr f : {0x53d040, 0x53d090, 0x53d100}) { thiscall(f, s, {out, out + 4}); h.add(ref<uint32_t>(out)); h.add(ref<uint32_t>(out + 4)); }
                for (const addr f : {0x53d420, 0x53d430}) h.add(thiscall(f, s) & (f == 0x53d420 ? 0xff : ~0u));
                const uint32_t bytes = uint32_t(sprite.data_bytes());
                result(h.value());
                h.add(hash(thiscall(0x53d460, s, {out}), bytes));
                h.add(hash(thiscall(0x53d480, s), bytes));
                if (const addr palette = thiscall(0x53d4a0, s)) h.add(hash(palette + 4, 512));

                result(h.value());
                Stream::bytes.clear();
                thiscall(0x53d160, s, {display, 0, 0});
                h.add_bytes(Stream::bytes.data(), Stream::bytes.size());

                result(h.value());
                const sim::Size size = size_of(s);
                const addr data = to_guest(sprite.data().get());
                for (int32_t i = 0; i < 60; ++i) {
                    ref<uint32_t>(out) = 0;
                    h.add(thiscall(0x53a3f0, s, {data, arg(i * 7919 % (size.width + 4) - 2), arg(i * 104729 % (size.height + 4) - 2), i % 9 ? out : 0}) & 0xff);
                    h.add(ref<uint32_t>(out));
                }
                result(h.value());
                h.add(thiscall(0x53d720, s, {arg(size.width % 50), 10, mask}) & 0xff);
                h.add(thiscall(0x53d720, s, {400, 290, mask}) & 0xff);
                result(h.value());

                if (size.width * size.height < 90'000 && !(sprite.flags() & sim::Image::kRuns) && sprite.bits_per_pixel() == 8) {
                    clip(surface, kPart);
                    clear_surface();
                    for (const int32_t how : {5, 1, 2, 3, 4, 0, 6, 7}) {
                        thiscall(0x53d840, s, {arg(how)});
                        ++turned;
                        const sim::Size now = size_of(s);
                        for (const sim::Point& p : places(now, kPart)) thiscall(0x53d570, s, {surface, arg(p.x), arg(p.y)});
                        result(surface_hash());
                        result(thiscall(0x53d720, s, {60, 20, mask}) & 0xff);
                    }
                    result(thiscall(0x53dd90, s) & 0xff);
                    thiscall(0x53d570, s, {surface, 50, 50});
                    result(surface_hash());
                }
                destroy(s);
            }
            return turned;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_GE(c.original_result, 40u);
    });
}

// Sprites to draw on: the interface keeps what is behind a picture in them.
TEST_F(SpriteCompare, Create) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const Comparison c = native.compare([&] {
            for (int32_t i = 0; i < kWidth * kHeight; ++i) ref<uint16_t>(pixels + uint32_t(2 * i)) = uint16_t(i * 31);
            for (const int32_t key : {-1, 0x3e0, 0}) for (const uint32_t flags : {0u, 2u, 4u}) {
                const addr s = call(kNew, {sim::Sprite::kBytes});
                thiscall(0x53c710, s, {61, 40, arg(key), 16, flags});
                const addr data = to_guest(ref<sim::Sprite>(s).data().get());
                thiscall(0x53d6c0, s, {0x1234});
                for (const sim::Point p : {sim::Point{20, 30}, {-9, 5}, {60, -11}, {250, 100}, {300, 220}, {12, 230}}) {
                    if (p.x + 61 <= kWidth) thiscall(0x53a270, s, {surface, data, arg(p.x), arg(p.y)});
                    result(hash(data, 61 * 40 * 2));
                }
                clip(surface, kPart);
                thiscall(0x53d140, s, {3, 4});
                thiscall(0x53d100, s, {out, out + 4});
                thiscall(0x53d570, s, {surface, 15, 14});
                thiscall(0x53d6c0, s, {arg(-1)});
                thiscall(0x53d440, s, {0x99});
                result(surface_hash());
                result(hash(data, 61 * 40 * 2));
                destroy(s);
            }
            call(0x53a3c0, {pixels, 0x4711, 77});
            return surface_hash();
        });
        EXPECT_TRUE(c) << c;
    });
}

// The functions that native code normally reaches without their addresses. High-resolution pictures call them there.
TEST_F(SpriteCompare, InnerFunctions) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const auto names = all_sprites();
        // The original makes a table on the heap when it shows a view for the first time; native code has none. So it is there before the comparison.
        const addr buffer = call(kNew, {sim::Sprite::kBytes});
        thiscall(0x53c710, buffer, {arg(kWidth * kViewPixelBytes), arg(kHeight), 0, 8, 0});
        thiscall(0x53c130, buffer, {surface, changed, view_pixels, 0, 0, 0});
        const Comparison c = native.compare([&] {
            uint32_t drawn = 0;
            clip(surface, kPart);
            clip(view, kPart);
            for (size_t i = 0; i < names.size(); i += 13) {
                const addr s = load(names[i], true);
                if (ref<uint32_t>(out)) continue;
                thiscall(0x53cea0, s);
                auto& sprite = ref<sim::Sprite>(s);
                const addr data = to_guest(sprite.data().get()), colours = to_guest(sprite.colours().get());
                const sim::Size size = size_of(s);
                clear_surface();
                thiscall(0x53a780, s, {surface, data, colours, 20, 30, arg(-1), arg(-1)});
                thiscall(0x53a780, s, {surface, data, colours, 60, 90, arg(sprite.row_bytes()), arg(sprite.rows())});
                result(surface_hash());
                if (size.width == 0) { destroy(s); continue; }
                clear_view();
                thiscall(0x53b300, s, {view, changed, data, colours, 10, 20, 0x1c8});
                if (sprite.bits_per_pixel() == 8 && (sprite.flags() & 0x13) == 3) {
                    thiscall(0x53bf00, s, {view, changed, data, 50, 60});
                    if (size.width <= 128) thiscall(0x53d690, s, {view, 90, 40});
                    ++drawn;
                }
                result(view_hash());
                for (uint32_t zoom = 0; zoom < 3; ++zoom) thiscall(0x53c130, buffer, {surface, changed, view_pixels, 0, 0, zoom});
                result(surface_hash());
                destroy(s);
            }
            return drawn;
        });
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 20u);
    });
}
