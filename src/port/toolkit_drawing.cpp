// What the window system draws with: functions of the original that belong to the drawing part.
#include <algorithm>
#include <cstring>
#include "port/guest_io.h"
#include "port/toolkit.h"
#include "sim/animation.h"
#include "sim/films.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
using namespace sim::gui;
using sim::AnimationSet;
using sim::Archives;
using sim::Point;
using sim::Rect;
using sim::Size;
using sim::Sprite;
namespace {
constexpr addr kScreen = 0x57c5c8, kScreenWidth = 0x574734, kScreenHeight = 0x574738;
constexpr uint32_t kWholePicture = uint32_t(-9999);
constexpr uint32_t kSpriteBytes = 0x50, kFontBytes = 0x9c8, kImageBytes = 0x11c, kAnimationSetBytes = 0x98;
constexpr uint32_t kText = 0x1000, kMaxText = 0x3000;   // behind the small things in the scratch memory

uint32_t u(int32_t v) { return uint32_t(v); }
addr at(const void* p) { return to_guest(p); }
// Original code cannot read the memory of native code.
addr readable(const char* text) {
    if (reinterpret_cast<uintptr_t>(text) < kArenaEnd) return at(text);
    char* const copy = &scratch<char>(kText);
    const size_t length = std::min<size_t>(std::strlen(text), kMaxText - 1);
    std::memcpy(copy, text, length);
    copy[length] = 0;
    return at(copy);
}
addr readable(const Rect& r) { return at(&(scratch<Rect>(0x80) = r)); }
// The function that a call instruction calls now: src/mirror gives some of them another target.
addr callee(addr call) { return call + 5 + ref<uint32_t>(call + 1); }
template <class T> void destroy_object(T* p) { if (p) thiscall(ref<addr>(p->vtable()), at(p), {1}); }

struct OriginalDrawing final : Drawing {
    Context& screen() override { return ref<Context>(ref<addr>(kScreen)); }
    Size screen_size() override { return {ref<int32_t>(kScreenWidth), ref<int32_t>(kScreenHeight)}; }
    Context* copy(Context& c) override { return ptr<Context>(thiscall(0x539ea0, at(&c))); }
    void destroy(Context* c) override { destroy_object(c); }
    void draw_on(Context& c, Sprite& s) override {
        const Pixel* const data = pixels(s);
        thiscall(0x539280, at(&c), {at(data), u(s.row_bytes() >> 1), u(s.rows()), u(s.row_bytes())});
    }
    void set_clip(Context& c, const Rect& r) override { thiscall(0x539660, at(&c), {u(r.left), u(r.top), u(r.right), u(r.bottom)}); }
    void clear_clip(Context& c) override { thiscall(0x5396e0, at(&c)); }
    void clear(Context& c) override { thiscall(0x539550, at(&c)); }
    void fill(Context& c, const Rect& r, Colour colour) override { thiscall(0x5395a0, at(&c), {readable(r), colour, 1}); }
    void copy_area(Context& to, const Rect& r, Context& from, int32_t x, int32_t y) override {
        thiscall(0x539380, at(&to), {u(r.left), u(r.top), u(r.right), u(r.bottom), at(&from), u(x), u(y)});
    }
    // The wide screen watches the second one.
    void draw_on_screen(Context& c) override { thiscall(0x538f60, at(&c)); }
    void show(Context& c) override { thiscall(0x539860, at(&c)); }
    void show_part(Context& c, const Rect& r) override { thiscall(0x538da0, at(&c), {u(r.left), u(r.top), u(r.right - r.left), u(r.bottom - r.top), 0, 0}); }
    Pixel pixel(Context& c, Colour colour) override { return Pixel(thiscall(0x539840, at(&c), {colour})); }

    Sprite* load_sprite(const char* file, Context& c, Archives& archives, bool& found) override {
        const addr sprite = at(sim::host().allocate(kSpriteBytes));
        int32_t& error = scratch<int32_t>();
        thiscall(0x53c7f0, sprite, {at(&c), at(&archives), readable(file), at(&error), 0, 0, 0});
        found = !error;
        return ptr<Sprite>(sprite);
    }
    Sprite* new_sprite(int32_t width, int32_t height, uint32_t key, bool has_key, bool has_position) override {
        const addr sprite = at(sim::host().allocate(kSpriteBytes));
        thiscall(0x53c710, sprite, {u(width), u(height), key, 16, (has_key ? 2u : 0u) | (has_position ? 4u : 0u)});
        return ptr<Sprite>(sprite);
    }
    void destroy(Sprite* s) override { destroy_object(s); }
    void draw(Sprite& s, Context& c, int32_t x, int32_t y) override { thiscall(0x53d570, at(&s), {at(&c), u(x), u(y)}); }
    void draw_background(Sprite& s, Context& c, int32_t x, int32_t y) override { thiscall(callee(0x52f400), at(&s), {at(&c), u(x), u(y)}); }
    void draw_element(Sprite& s, Context& c, int32_t x, int32_t y) override { thiscall(callee(0x52b3e5), at(&s), {at(&c), u(x), u(y)}); }
    void fill(Sprite& s, uint32_t pixel) override { thiscall(0x53d6c0, at(&s), {pixel}); }
    void make_transparent(Sprite& s) override { fill(s, uint32_t(-1)); }
    uint32_t transparent_pixel(Sprite& s) override { return thiscall(0x53d430, at(&s)); }
    void set_transparent_pixel(Sprite& s, uint32_t pixel) override { thiscall(0x53d440, at(&s), {pixel}); }
    Pixel* pixels(Sprite& s) override { return ptr<Pixel>(thiscall(0x53d480, at(&s))); }
    bool hit(Sprite& s, int32_t x, int32_t y) override { return thiscall(0x53a3f0, at(&s), {at(pixels(s)), u(x), u(y), 0}) != 0; }
    void turn(Sprite& s, uint32_t eighths) override { thiscall(0x53d840, at(&s), {eighths}); }
    void make_checkered(Sprite& s) override { thiscall(0x53dd90, at(&s)); }
    void take_from(Sprite& s, Context& c, int32_t x, int32_t y) override { thiscall(0x53a270, at(&s), {at(&c), at(pixels(s)), u(x), u(y)}); }

    sim::gui::Font* load_font(const char* file, Context& c, Archives& archives) override {
        const addr font = at(sim::host().allocate(kFontBytes));
        int32_t& error = scratch<int32_t>();
        thiscall(0x535180, font, {at(&c), at(&archives), readable(file), at(&error)});
        if (!error) return ptr<sim::gui::Font>(font);
        destroy(ptr<sim::gui::Font>(font));
        return nullptr;
    }
    void destroy(sim::gui::Font* f) override {
        if (!f) return;
        thiscall(0x5354e0, at(f));
        sim::host().release(f);
    }
    int32_t width(sim::gui::Font& f, const char* text) override { return int32_t(thiscall(0x5355f0, at(&f), {readable(text)})); }
    int32_t width(sim::gui::Font& f, uint8_t character) override { return uint8_t(thiscall(0x535650, at(&f), {character})); }
    int32_t first_width(sim::gui::Font& f) override { return uint8_t(thiscall(0x535690, at(&f))); }
    void set_position(sim::gui::Font& f, int32_t x, int32_t y, int32_t align) override { thiscall(0x535570, at(&f), {u(x), u(y), u(align)}); }
    void move_to(sim::gui::Font& f, int32_t x, int32_t y) override { thiscall(0x5355d0, at(&f), {u(x), u(y)}); }
    Point position(sim::gui::Font& f) override {
        Point& p = scratch<Point>();
        thiscall(0x5355b0, at(&f), {at(&p.x), at(&p.y)});
        return p;
    }
    void set_colour(sim::gui::Font& f, Colour c) override { thiscall(0x535500, at(&f), {c}); }
    Colour colour(sim::gui::Font& f) override { return thiscall(0x535510, at(&f)); }
    void draw(sim::gui::Font& f, Context& c, const char* text) override { thiscall(0x535740, at(&f), {at(&c), readable(text)}); }
    void draw(sim::gui::Font& f, Context& c, uint8_t character) override { thiscall(0x535800, at(&f), {at(&c), character}); }
    void wrap(sim::gui::Font& f, char* text, int32_t width) override { thiscall(0x535c10, at(&f), {at(text), u(width)}); }

    Image* load_image(const char* file, Context& c, Archives& archives) override {
        const addr image = at(sim::host().allocate(kImageBytes));
        int32_t& error = scratch<int32_t>();
        thiscall(0x535fc0, image, {readable(file), at(&c), at(&archives), at(&error), 0});
        if (error) {
            destroy_object(ptr<Image>(image));
            return nullptr;
        }
        thiscall(0x536ea0, image, {at(&c), 1, 1});      // to the pixels of the screen
        return ptr<Image>(image);
    }
    static Image* make_image(int32_t width, int32_t height, uint32_t kind) {
        const addr image = at(sim::host().allocate(kImageBytes));
        thiscall(0x537230, image, {u(width), u(height), kind});
        return ptr<Image>(image);
    }
    Image* new_image(int32_t width, int32_t height) override { return make_image(width, height, 0x10); }
    void destroy(Image* i) override { destroy_object(i); }
    void draw(Image& i, Context& c, int32_t x, int32_t y) override { thiscall(0x5374e0, at(&i), {at(&c), u(x), u(y), kWholePicture, kWholePicture, 0, 0}); }
    void draw_background(Image& i, Context& c, int32_t x, int32_t y) override {
        thiscall(callee(0x52f422), at(&i), {at(&c), u(x), u(y), kWholePicture, kWholePicture, 0, 0});
    }
    void draw_part(Image& i, Context& c, const Rect& r) override {
        thiscall(0x5374e0, at(&i), {at(&c), u(r.left), u(r.top), u(r.right - r.left), u(r.bottom - r.top), u(r.left), u(r.top)});
    }
    void take_from(Image& i, Context& c, int32_t x, int32_t y) override { thiscall(0x537390, at(&i), {at(&c), u(x), u(y)}); }
    Image* copy_part(Context& c, const Rect& r) override {
        Image* const image = make_image(r.right, r.bottom, 2);
        take_from(*image, c, r.left, r.top);
        return image;
    }
    void clear(Image& i) override { thiscall(0x5374b0, at(&i)); }

    AnimationSet* load_animation(const char* file, Context& c, Archives& archives) override {
        const addr set = at(sim::host().allocate(kAnimationSetBytes));
        int32_t& error = scratch<int32_t>();
        thiscall(0x532c40, set, {at(&c), at(&archives), readable(file), at(&error), 0});
        if (!error) return ptr<AnimationSet>(set);
        destroy(ptr<AnimationSet>(set));
        return nullptr;
    }
    void draw(AnimationSet& s, Context& c, int32_t animation, int32_t x, int32_t y) override {
        const auto dx = std::bit_cast<std::array<uint32_t, 2>>(double(x)), dy = std::bit_cast<std::array<uint32_t, 2>>(double(y));
        thiscall(0x5343d0, at(&s), {at(&c), u(animation), dx[0], dx[1], dy[0], dy[1]});
    }
    void destroy(AnimationSet* s) override { destroy_object(s); }
} g_drawing;

// The film library, through the imports of the original: see src/port/films.cpp.
struct ImportedFilms final : sim::Films {
    static uint32_t bink(addr import, std::initializer_list<uint32_t> arguments) { return call(ref<addr>(import), arguments); }
    uint32_t prepare_sound() override {
        const uint32_t sound = thiscall(0x54a5d0, ref<addr>(0x57ba0c));
        if (sound) bink(0x55c2bc, {ref<addr>(0x55c29c), sound}); // BinkSetSoundSystem(BinkOpenDirectSound, sound)
        return sound;
    }
    uint32_t open(Archives& archives, const char* file) override {
        constexpr uint32_t kFileHandle = 0x800000;
        return bink(0x55c2c0, {thiscall(0x4025e0, at(&archives), {readable(file)}), kFileHandle});
    }
    void close(uint32_t film) override { bink(0x55c2b8, {film}); }
    void release_sound(uint32_t sound) override { call(ref<addr>(ref<addr>(sound) + 8), {sound}); }
    Size size(uint32_t film) override { return ref<Size>(film); }
    bool frame_is_due(uint32_t film) override { return !bink(0x55c2ac, {film}); }
    void rewind(uint32_t film) override { bink(0x55c2b4, {film, 1, 0}); }
} g_films;
} // namespace

Drawing& original_drawing() { return g_drawing; }
void connect_films() { sim::set_films(g_films); }
} // namespace pc2::port
