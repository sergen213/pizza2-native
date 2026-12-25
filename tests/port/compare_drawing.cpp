// Surfaces, fonts, palettes and pictures.
#include "drawing_objects.h"
#include <random>
#include "sim/font.h"
#include "sim/picture.h"

using namespace pc2;
using namespace pc2::live;
namespace {
constexpr sim::Rect kWhole{0, 0, 330, 250}, kPart{23, 17, 214, 171};
void write_stream(guest::Call& c) {                 // fwrite
    const auto* const p = ptr<uint8_t>(c.args[0]);
    Stream::bytes.insert(Stream::bytes.end(), p, p + c.args[1] * c.args[2]);
    c.r.eax = c.args[2];
}
uint32_t stream_hash() { Hash h; h.add_bytes(Stream::bytes.data(), Stream::bytes.size()); Stream::bytes.clear(); return h.value(); }
void destroy(addr object) { thiscall(ref<addr>(ref<addr>(object)), object, {1}); }
} // namespace

TEST_F(DrawingCompare, Fonts) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const std::vector<File> names = files(".fnt");
        ASSERT_GE(names.size(), 12u);
        std::string all;
        for (int32_t i = 32; i < 256; ++i) { all += char(i); if (i % 24 == 0) all += '\n'; }
        const addr letters = text(all), missing = text("missing.fnt"), work = memory(1024);
        const std::string sentence = "The quick brown fox, 1234 jumps\nover\xe4\xf6\xfc the lazy dog and does not come back before the evening comes.  Two spaces; aLongWordThatFitsNowhereAtAll.";
        const Comparison c = native.compare([&] {
            uint32_t shown = 0;
            for (const File& name : names) {
                const addr f = call(kNew, {0x9c8});
                thiscall(0x535180, f, {0, name.archives, name.name, out});
                result(ref<uint32_t>(out));
                Hash h;
                for (uint32_t i = 0; i < 260; ++i) h.add(thiscall(0x535650, f, {i}));
                h.add(thiscall(0x535690, f));
                for (const addr t : {letters}) { h.add(thiscall(0x5355f0, f, {t})); for (int32_t i = 0; i < 40; i += 7) h.add(thiscall(0x5356c0, f, {t, arg(i), arg(i * 9)})); }
                for (const int32_t width : {60, 100, 170, 300}) {
                    std::memcpy(ptr(work), sentence.c_str(), sentence.size() + 1);
                    thiscall(0x535c10, f, {work, arg(width)});
                    h.add(hash(work, sentence.size() + 1));
                    clip(surface, kPart);
                    clear_surface();
                    thiscall(0x535500, f, {0x30c0f0 + uint32_t(width)});
                    h.add(thiscall(0x535510, f));
                    for (uint32_t align = 0; align < 3; ++align) {
                        thiscall(width % 100 ? 0x535570 : 0x535520, f, {arg(align * 80 + 20), arg(align * 30 + 12), align});
                        thiscall(0x535740, f, {surface, work});
                        thiscall(0x5355b0, f, {out, out + 4});
                        h.add(hash(out, 8));
                    }
                    result(surface_hash());
                }
                clip(surface, kWhole);
                clear_surface();
                const uint32_t before = surface_hash();
                thiscall(0x535520, f, {2, 2, 0});
                thiscall(0x535740, f, {surface, letters});
                shown += surface_hash() != before;
                result(surface_hash());
                thiscall(0x5355d0, f, {31, 200});
                for (const char l : {'A', 'g', ' ', '\xfc', '\x01'}) thiscall(0x535800, f, {surface, uint32_t(uint8_t(l))});
                result(surface_hash());
                auto& font = ref<sim::Font>(f);
                const addr pixels_of_g = to_guest(font.data()['g' - ' '].get());
                if (pixels_of_g) for (const int32_t left : {0, 7, -40}) thiscall(0x5358d0, f, {surface, pixels_of_g, font.widths()['g' - ' '], font.heights()['g' - ' '], arg(left), 3});
                result(surface_hash());
                result(h.value());
                thiscall(0x5354e0, f);
                call(kDelete, {f});
            }
            const addr f = call(kNew, {0x9c8});
            thiscall(0x535180, f, {0, names[0].archives, missing, out});
            result(ref<uint32_t>(out));
            return shown;
        }, other_file_access(false));
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, names.size());
    });
}

TEST_F(DrawingCompare, Pictures) {
    replace(0x54fb27, write_stream, 0);
    replace(0x54fc60, [](guest::Call& c) { Stream::bytes.push_back(uint8_t(c.args[0])); c.r.eax = c.args[0]; }, 0); // fputc
    replace(0x54dfe0, [](guest::Call& c) { c.r.eax = *ptr<char>(c.args[1]) == 'w'; }, 0); // fopen; there is nothing to read outside of the archives
    replace(0x54dee4, [](guest::Call& c) { c.r.eax = 0; }, 0);
    on_guest([&] {
        const Installed native(install);
        prepare();
        std::vector<File> names = files(".tga");
        for (const File& f : files(".pcx")) names.push_back(f);
        ASSERT_GE(names.size(), 20u);
        names.push_back({names[0].archives, text("missing.tga")});
        names.push_back({names[0].archives, text("picture.bmp")});
        const CompareOptions o = other_file_access(true); // the original unpacks files in copies
        const Comparison c = native.compare([&] {
            uint32_t loaded = 0;
            for (const File& name : names) {
                const addr p = call(kNew, {sim::Picture::kBytes});
                std::memset(ptr(p), 0, sim::Picture::kBytes);
                thiscall(0x535fc0, p, {name.name, display, name.archives, out, 0});
                result(ref<uint32_t>(out));
                if (ref<uint32_t>(out)) continue;
                ++loaded;
                auto& picture = ref<sim::Picture>(p);
                const int32_t w = picture.width(), h = picture.height(), bits = picture.bits_per_pixel();
                result(uint32_t(w * 10'000 + h));
                result(hash(p + 0x0c, 6));
                result(hash(p + 0x1c, std::strlen(picture.name())));
                result(hash(to_guest(picture.data().get()), size_t(w) * h * (bits / 8)));
                if (const addr colours = thiscall(0x537c30, p)) result(hash(colours, 768));
                const auto draw = [&](sim::Rect r, int32_t x, int32_t y, int32_t width, int32_t height, int32_t fx, int32_t fy) {
                    clip(surface, r);
                    thiscall(0x5374e0, p, {surface, arg(x), arg(y), arg(width), arg(height), arg(fx), arg(fy)});
                };
                clear_surface();
                draw(kWhole, 0, 0, -9999, -9999, 0, 0);
                result(surface_hash());
                clear_surface();
                draw(kPart, 5, 6, 90, 70, 10, 8);
                draw(kPart, 150, 100, 200, 200, w / 2, h / 2);
                draw(kPart, 60, 90, 50, 40, -5, -7);
                draw(kPart, 300, 90, 50, 40, 0, 0);
                result(surface_hash());
                if (bits == 8 && w >= 1000) {
                    for (const sim::Rect& r : {kWhole, kPart}) for (const sim::Point from : {sim::Point{100, 90}, {w - 80, h - 60}, {-50, -40}, {5, 7}}) {
                        clip(view, r);
                        clear_view();
                        if (from.x >= 0) thiscall(0x5376b0, p, {view, changed, arg(from.x), arg(from.y), 0, 0});
                        result(view_hash());
                    }
                }
                if (w <= 1024) for (const uint32_t packed : {0u, 1u}) if (bits == 8 || bits == 16) {
                    thiscall(0x5377f0, p, {display, packed, name.name});
                    // The original looks beyond the end of a row, so it may end a packet earlier: compare what is in the file.
                    if (!packed) { result(stream_hash()); continue; }
                    Hash content;
                    const size_t bytes = size_t(bits / 8);
                    size_t at = 18 + (bits == 8 ? 768 : 0);
                    content.add_bytes(Stream::bytes.data(), at);
                    while (at < Stream::bytes.size()) {
                        const uint8_t head = Stream::bytes[at++];
                        const size_t count = (head & 0x7f) + 1u;
                        for (size_t i = 0; i < count; ++i) content.add_bytes(&Stream::bytes.at(at + (head & 0x80 ? 0 : i * bytes)), bytes);
                        at += (head & 0x80 ? 1 : count) * bytes;
                    }
                    Stream::bytes.clear();
                    result(content.value());
                }
                if (bits == 8) {
                    result(hash(thiscall(0x536ea0, p, {display, 1, 1}), size_t(w) * h * 2));
                    clear_surface();
                    draw(kPart, 5, 6, 90, 70, 10, 8);
                    result(surface_hash());
                }
                destroy(p);
            }
            return loaded;
        }, o);
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(c.original_result, names.size() - 2);
    });
}

TEST_F(DrawingCompare, PicturesToDrawOn) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const Comparison c = native.compare([&] {
            const addr child = thiscall(0x539ea0, display);
            for (const uint32_t kind : {1u, 2u, 3u, 4u, 8u, 15u, 16u, 24u, 32u}) {
                const addr p = call(kNew, {sim::Picture::kBytes});
                std::memset(ptr(p), 0, sim::Picture::kBytes);
                thiscall(0x537230, p, {90, 60, kind});
                auto& picture = ref<sim::Picture>(p);
                thiscall(0x5374b0, p);
                thiscall(0x5377d0, p, {child});
                result(hash(child + 4, 0x90 - 4));
                result(hash(to_guest(picture.data().get()), size_t(90 * 60 * picture.bits_per_pixel() / 8)));
                for (int32_t i = 0; i < kWidth * kHeight; ++i) ref<uint16_t>(pixels + uint32_t(2 * i)) = uint16_t(i * 31);
                for (const sim::Point at : {sim::Point{20, 30}, {5, -11}, {240, 100}, {100, 220}, {10, 400}, {10, -60}}) {
                    result(thiscall(0x537390, p, {surface, arg(at.x), arg(at.y)}) & 0xff);
                    result(hash(to_guest(picture.data().get()), size_t(90 * 60 * picture.bits_per_pixel() / 8)));
                }
                destroy(p);
            }
            destroy(child);
            return 0u;
        });
        EXPECT_TRUE(c) << c;
    });
}

TEST_F(DrawingCompare, Surfaces) {
    on_guest([&] {
        const Installed native(install);
        prepare();
        const Comparison c = native.compare([&] {
            std::minstd_rand random(5);
            const auto number = [&](int32_t from, int32_t to) { return from + int32_t(random() % uint32_t(to - from + 1)); };
            const addr other_pixels = pixels, other = thiscall(0x539ea0, surface);
            const addr target = call(kNew, {uint32_t(kWidth * kHeight * 2)});
            thiscall(0x539280, other, {target, arg(kWidth), arg(kHeight), arg(kWidth * 2)});
            for (int32_t i = 0; i < kWidth * kHeight; ++i) ref<uint16_t>(other_pixels + uint32_t(2 * i)) = uint16_t(i * 31);
            thiscall(0x539550, other);
            result(hash(target, size_t(kWidth) * kHeight * 2));
            for (int32_t i = 0; i < 400; ++i) {
                sim::Rect r{number(-40, 300), number(-40, 200), 0, 0};
                r.right = number(r.left, 380);      // never turned round: the original would draw a point beside such a clip
                r.bottom = number(r.top, 300);
                clip(i % 3 ? other : surface, r);
                thiscall(0x5396b0, i % 3 ? other : surface, {out, out + 4, out + 8, out + 12});
                result(hash(out, 16));
                ref<sim::Rect>(out) = {number(-40, 300), number(-40, 200), number(-10, 380), number(0, 300)};
                thiscall(0x5395a0, other, {out, uint32_t(random()) & 0xffffff, arg(i & 1)});
                thiscall(0x539380, other, {arg(number(0, 60)), arg(number(0, 60)), arg(number(-5, 200)), arg(number(-5, 200)), surface, arg(number(0, 60)), arg(number(0, 60))});
                call(0x53e5a0, {other, arg(number(-30, 350)), arg(number(-30, 270)), arg(number(0, 90)), uint32_t(random()) & 0xffff});
                result(hash(target, size_t(kWidth) * kHeight * 2));
                clip(view, r);
                const uint32_t x = arg(number(-30, 350)), y = arg(number(-30, 270)), one = random() & 0xffffff, two = random() & 0xffffff;
                call(0x53e1e0, {view, x, y, arg(number(-30, 350)), arg(number(-30, 270)), one, two, 1});
                call(0x53e1e0, {view, x, y, x, arg(number(-30, 270)), one, two, 1});
                call(0x53e1e0, {view, x, y, arg(number(-30, 350)), y, one, two, 1});
                call(0x53de60, {view, y, x, x, arg(number(-30, 270)), one, 1});
                call(0x53e140, {view, x, y, one & 0xffff});
                result(view_hash());
                result(thiscall(0x5397e0, other, {one & 255, one >> 8 & 255, one >> 16}) & 0xffff);
                result(thiscall(0x539840, other, {two}) & 0xffff);
            }
            thiscall(0x5396e0, other);
            thiscall(0x539340, other, {target, 999});
            thiscall(0x5392e0, other, {target, 20, 30, 40});
            thiscall(0x539f20, other);
            result(thiscall(0x539f00, other));
            ref<sim::Rect>(out) = {10, 20, 30, 41};
            thiscall(0x539930, other, {out});
            result(hash(other + 4, 0x3c));
            // The tree of surfaces
            const addr second = thiscall(0x539ea0, other), third = thiscall(0x539ea0, other), fourth = thiscall(0x539ea0, third);
            thiscall(0x538870, fourth, {surface});
            thiscall(0x539e70, surface);
            thiscall(0x539e20, other, {second});
            thiscall(0x539e00, surface, {second});
            thiscall(0x538930, second, {0});
            thiscall(0x538930, second, {display});
            for (const addr s : {other, second, third, fourth}) result(hash(s + 4, 0x3c));
            const addr fifth = call(kNew, {sim::Surface::kBytes});
            thiscall(0x537d80, fifth, {second});
            result(hash(fifth + 4, 0x3c));
            destroy(third);
            thiscall(0x539e90, second);
            result(ref<uint32_t>(fourth + 0x54));
            return result_count;
        });
        EXPECT_TRUE(c) << c;
        EXPECT_GT(c.original_result, 1000u);
    });
}

TEST_F(DrawingCompare, Palettes) {
    replace(0x54fb27, write_stream, 0);
    on_guest([&] {
        const Installed native(install);
        prepare();
        const addr colours = memory(768);
        for (uint32_t i = 0; i < 768; ++i) ref<uint8_t>(colours + i) = uint8_t(i * 37);
        const Comparison c = native.compare([&] {
            const addr set = call(kNew, {12}), list = call(kNew, {12});
            ref<addr>(set) = list;
            ref<uint32_t>(set + 4) = 0;
            ref<uint32_t>(set + 8) = 3;
            for (uint32_t i = 0; i < 3; ++i) {
                const addr p = call(kNew, {0x20c});
                std::memset(ptr(p), 0, 0x20c);
                ref<uint8_t>(colours + 5) = uint8_t(i);
                thiscall(0x535d70, p, {i & 1, colours, i == 2});
                if (i < 2) thiscall(0x535e20, p, {1});
                thiscall(0x535e50, p, {~i & 1});
                ref<addr>(list + 4 * i) = p;
                if (i < 2) for (uint32_t variant = 0; variant < 8; ++variant) for (const uint32_t six_bits : {0u, 1u}) {
                    thiscall(0x48ce70, 0, {p, six_bits, variant});
                    result(hash(p, 0x20c));
                }
            }
            for (uint32_t i = 0; i < 5; ++i) result(thiscall(0x535d50, set, {i - 1}) != 0);
            for (uint32_t i = 0; i < 2; ++i) result(thiscall(0x535cb0, set, {ref<addr>(list + 4 * i)}));
            result(stream_hash());
            thiscall(0x535cf0, set);
            const addr last = call(kNew, {0x20c});
            thiscall(0x535d70, last, {1, colours, 0});
            thiscall(0x535e10, last);
            return result_count;
        });
        EXPECT_TRUE(c) << c;
    });
}
