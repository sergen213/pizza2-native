// Drawing: surfaces, sprites, fonts, pictures and the view of a map.
#include "port/drawing.h"
#include <algorithm>
#include <cstdio>
#include "game/internal.h"
#include "port/guest_io.h"
#include "port/internal.h"
#include "port/port.h"
#include "port/recipes.h"
#include "port/seam.h"
#include "sim/animation.h"
#include "sim/font.h"
#include "sim/game.h"
#include "sim/map.h"
#include "sim/map_picture.h"
#include "sim/map_walk.h"
#include "sim/palette.h"
#include "sim/picture.h"
#include "sim/sprite.h"
#include "sim/sprite_library.h"
#include "sim/surface.h"

namespace pc2::port {
using namespace guest;
namespace {
constexpr addr kDisplay = 0x57c5c8, kScreenWidth = 0x574734, kScreenHeight = 0x574738, kSpriteLock = 0x585520, kDaylight = 0x585518;
constexpr addr kViewWidth = 0x571950, kViewHeight = 0x571954, kZoom = 0x580a50, kChangedArea = 0x58072c, kShowsGhost = 0x580a4c, kGhostArea = 0x5719a8;
constexpr addr kPersonShadow = 0x580730, kInnerDots = 0x5806ec, kOuterDots = 0x58070c, kCityName = 0x57bb44;
constexpr addr kSurfaceVtable = 0x55c818, kSpriteVtable = 0x55c82c, kImageVtable = 0x55c828, kPictureVtable = 0x55c814, kLibraryVtable = 0x55c5d0;
// Of the C library, whose files the callers of these functions bring
constexpr addr kOpen = 0x54dfe0, kClose = 0x54dee4, kWriteBlock = 0x54fb27;
constexpr uint32_t kNoFont = 801, kNoPicture = 501, kNoAnimations = 402;

template <class T> T& self(const Call& c) { return ref<T>(c.r.ecx); }
template <class T> uint32_t at(T& object) { return to_guest(&object); }
const int32_t* ints(const Call& c) { return reinterpret_cast<const int32_t*>(c.args); }
double number(const Call& c, int32_t index) { double v; std::memcpy(&v, c.args + index, sizeof v); return v; }
sim::Map& map(const Call& c) { return self<sim::Map>(c); }
sim::Surface& surface(int32_t a) { return ref<sim::Surface>(addr(a)); }
sim::ChangedArea& area(int32_t a) { return ref<sim::ChangedArea>(addr(a)); }
void out(addr to, int32_t value) { ref<int32_t>(to) = value; }

// A file of the C library.
class FileStream final : public sim::Writer {
public:
    explicit FileStream(addr file) : file_(file) {}
    void write(const void* from, uint32_t bytes) override {
        const auto* p = static_cast<const uint8_t*>(from);
        for (uint32_t count; bytes; bytes -= count, p += count) {
            const bool reachable = reinterpret_cast<uintptr_t>(p) < kArenaEnd;
            count = reachable ? bytes : std::min(bytes, kScratchBytes);
            if (!reachable) std::memcpy(&scratch<uint8_t>(), p, count);
            call(kWriteBlock, {to_guest(reachable ? p : &scratch<uint8_t>()), 1, count, file_});
        }
    }
private:
    addr file_;
};

// Functions that others hook: src/mirror/recorder.cpp and src/game/widescreen.cpp.
Seam g_draw(0x53a780), g_draw_in_view(0x53b300), g_draw_figure(0x53b8f0), g_draw_letter(0x5358d0), g_turn(0x53d840), g_compose(0x4ea400), g_ground(0x5376b0),
    g_bake(0x4f4400), g_darken(0x4f4960), g_recolour(0x48ce70), g_left(0x4eda60), g_right(0x4edaf0), g_clear(0x539550), g_fill(0x5395a0), g_show(0x539860),
    g_fill_sprite(0x53d6c0), g_checkered(0x53dd90), g_draw_picture(0x5374e0), g_capture(0x537390), g_destroy_sprite(0x53cf40), g_destroy_picture(0x537350),
    g_destroy_animations(0x5335f0);

struct Adapter final : sim::DrawingPorts {
    sim::Surface& display_surface() override { return ref<sim::Surface>(ref<addr>(kDisplay)); }
    sim::Size screen() override { return {ref<int32_t>(kScreenWidth), ref<int32_t>(kScreenHeight)}; }
    sim::Lock& sprite_lock() override { return ref<sim::Lock>(kSpriteLock); }
    int32_t& daylight() override { return ref<int32_t>(kDaylight); }

    sim::Size view_size() override { return {ref<int32_t>(kViewWidth), ref<int32_t>(kViewHeight)}; }
    int32_t zoom() override { return ref<int32_t>(kZoom); }
    sim::Ptr<sim::ChangedArea>& changed_area() override { return ref<sim::Ptr<sim::ChangedArea>>(kChangedArea); }
    int32_t& shows_ghost() override { return ref<int32_t>(kShowsGhost); }
    sim::Rect& ghost_area() override { return ref<sim::Rect>(kGhostArea); }
    int32_t decoration_chance() override { return game::decoration_chance(); }
    sim::Ptr<sim::Sprite>& person_shadow() override { return ref<sim::Ptr<sim::Sprite>>(kPersonShadow); }
    sim::Ptr<sim::Sprite>* range_dots(bool outer) override { return ptr<sim::Ptr<sim::Sprite>>(outer ? kOuterDots : kInnerDots); }
    void city_picture_name(char (&name)[256]) override { std::snprintf(name, sizeof name, "%s.tga", ptr<char>(kCityName)); }

    void clear(sim::Surface& s) override { g_clear.hooked() ? void(g_clear.call(at(s), {})) : s.clear_pixels(); }
    void fill(sim::Surface& s, const sim::Rect& r, uint16_t colour) override {
        if (!g_fill.hooked()) return s.fill_pixels(r, colour);
        constexpr uint32_t kIsPixel = 0;                    // not 0xBBGGRR
        g_fill.call(at(s), {at(scratch<sim::Rect>() = r), colour, kIsPixel});
    }
    void show(sim::Surface& s) override { g_show.hooked() ? void(g_show.call(at(s), {})) : s.show_picture(); }
    void fill(sim::Sprite& s, int32_t colour) override { g_fill_sprite.hooked() ? void(g_fill_sprite.call(at(s), {uint32_t(colour)})) : s.fill_pixels(colour); }
    void turn_to(sim::Sprite& s, int32_t how) override { g_turn.hooked() ? void(g_turn.call(at(s), {uint32_t(how)})) : s.make_turned_copy(how); }
    void draw_checkered(sim::Sprite& s) override { g_checkered.hooked() ? void(g_checkered.call(at(s), {})) : void(s.hide_every_second_pixel()); }
    void draw(sim::Picture& p, sim::Surface& s, int32_t x, int32_t y, int32_t width, int32_t height, int32_t from_x, int32_t from_y) override {
        if (!g_draw_picture.hooked()) return p.draw_pixels(s, x, y, width, height, from_x, from_y);
        g_draw_picture.call(at(p), {at(s), uint32_t(x), uint32_t(y), uint32_t(width), uint32_t(height), uint32_t(from_x), uint32_t(from_y)});
    }
    bool capture(sim::Picture& p, sim::Surface& s, int32_t x, int32_t y) override {
        return g_capture.hooked() ? uint8_t(g_capture.call(at(p), {at(s), uint32_t(x), uint32_t(y)})) != 0 : p.capture_pixels(s, x, y);
    }
    void destroy(sim::Sprite& s) override { g_destroy_sprite.hooked() ? void(g_destroy_sprite.call(at(s), {})) : s.destroy(); }
    void destroy(sim::Picture& p) override { g_destroy_picture.hooked() ? void(g_destroy_picture.call(at(p), {})) : p.destroy(); }
    void destroy(sim::AnimationSet& s) override { g_destroy_animations.hooked() ? void(g_destroy_animations.call(at(s), {})) : s.destroy(); }
    void draw(sim::Image& i, sim::Surface& s, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, int32_t width_bytes,
        int32_t height) override {
        if (!g_draw.hooked()) return i.draw(s, data, colours, x, y, width_bytes, height);
        g_draw.call(at(i), {at(s), to_guest(data), to_guest(colours), uint32_t(x), uint32_t(y), uint32_t(width_bytes), uint32_t(height)});
    }
    void draw_in_view(sim::Image& i, sim::Surface& s, sim::ChangedArea& changed, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y,
        uint8_t light) override {
        if (!g_draw_in_view.hooked()) return i.draw_in_view(s, changed, data, colours, x, y, light);
        g_draw_in_view.call(at(i), {at(s), at(changed), to_guest(data), to_guest(colours), uint32_t(x), uint32_t(y), light});
    }
    void draw_figure(sim::Image& i, sim::Surface& s, const uint8_t* data, const uint16_t* colours, int32_t x, int32_t y, sim::Image::Figure way,
        uint32_t outline) override {
        if (!g_draw_figure.hooked()) return i.draw_figure(s, data, colours, x, y, way, sim::to_16_bits(outline));
        g_draw_figure.call(at(i), {at(s), to_guest(data), to_guest(colours), uint32_t(x), uint32_t(y), uint32_t(way), outline});
    }
    void draw_letter(sim::Font& f, sim::Surface& s, const uint8_t* data, int32_t half_pixels, int32_t height, int32_t left, int32_t top) override {
        if (!g_draw_letter.hooked()) return f.draw_pixels(s, data, half_pixels, height, left, top);
        g_draw_letter.call(at(f), {at(s), to_guest(data), uint32_t(half_pixels), uint32_t(height), uint32_t(left), uint32_t(top)});
    }
    void compose(sim::SpriteLibrary& l) override { g_compose.hooked() ? void(g_compose.call(at(l), {})) : l.compose(); }
    void draw_picture_ground(sim::Picture& p, sim::Surface& s, sim::ChangedArea& changed, int32_t from_x, int32_t from_y) override {
        if (!g_ground.hooked()) return p.draw_ground(s, changed, from_x, from_y, 0, 0, uint8_t(daylight()));
        g_ground.call(at(p), {at(s), at(changed), uint32_t(from_x), uint32_t(from_y), 0, 0});
    }
    void draw_room_ground(sim::Sprite& ground, sim::Surface& s, sim::ChangedArea& changed, int32_t x, int32_t y) override {
        game::draw_room_ground(at(ground), at(s), at(changed), x, y, uint32_t(sim::Sprite::kDaylight));
    }
    void bake_ground(sim::Map& m, const sim::Rect* part) override {
        g_bake.hooked() ? void(g_bake.call(at(m), {ref<addr>(kDisplay), to_guest(part)})) : m.bake_ground(part);
    }
    void darken_ground(sim::Map& m, sim::Picture& shadows) override {
        if (!g_darken.hooked()) return m.darken_ground(shadows);
        g_darken.call(at(m), {uint32_t(m.view_x()), uint32_t(m.view_y()), at(shadows), to_guest(m.shades())});
    }
    void left_corner(sim::Map& m, sim::Rect& r, int32_t& column, int32_t& row) override {
        if (!g_left.hooked()) return m.left_corner(r, column, row);
        const StackMemory memory(sizeof(sim::Rect) + 2 * sizeof(int32_t));
        auto& rect = ref<sim::Rect>(memory.at());
        rect = r;
        g_left.call(at(m), {memory.at(), memory.at(sizeof rect), memory.at(sizeof rect + 4)});
        r = rect;
        column = ref<int32_t>(memory.at(sizeof rect));
        row = ref<int32_t>(memory.at(sizeof rect + 4));
    }
    void right_corner(sim::Map& m, const sim::Rect& r, int32_t& column, int32_t& row) override {
        if (!g_right.hooked()) return m.right_corner(r, column, row);
        const StackMemory memory(sizeof(sim::Rect) + 2 * sizeof(int32_t));
        ref<sim::Rect>(memory.at()) = r;
        g_right.call(at(m), {memory.at(), memory.at(sizeof r), memory.at(sizeof r + 4)});
        column = ref<int32_t>(memory.at(sizeof r));
        row = ref<int32_t>(memory.at(sizeof r + 4));
    }
    void recolour(sim::Palette& p, int32_t variant) override {
        if (!g_recolour.hooked()) return p.recolour(true, variant);
        g_recolour.call(at(sim::game()), {at(p), true, uint32_t(variant)});
    }
} g_drawing;

constexpr Replacement kDrawing[] = {
    // surfaces
    {0x537d80, "create child surface", {0x53, 0x56, 0x8b, 0xf1, 0x57}, [](Call& c) {
        auto& s = self<sim::Surface>(c);
        s.vtable() = kSurfaceVtable;
        s.create(ptr<sim::Surface>(c.args[0]));
        c.r.eax = c.r.ecx;
    }, 4, true},
    native<&sim::Surface::share_display> (0x538870, "share display",  {0x33, 0xc0, 0x56, 0x88, 0x41}),
    native<&sim::Surface::attach_display>(0x538930, "attach display", {0x8b, 0x44, 0x24, 0x04, 0x56}),
    {0x538a80, "destroy surface", {0x56, 0x57, 0x8b, 0xf9, 0x8b}, [](Call& c) {
        auto& s = self<sim::Surface>(c);
        s.vtable() = kSurfaceVtable;
        s.destroy();
    }, 0, true},
    {0x539280, "aim surface at memory", {0x56, 0x57, 0x8b, 0xf1, 0xe8}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::Surface>(c).aim_at(ptr<uint16_t>(a[0]), uint16_t(a[1]), uint16_t(a[2]), int32_t(a[3]), false);
    }, 16, true},
    {0x5392e0, "aim surface at display", {0x56, 0x57, 0x8b, 0xf1, 0xe8}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::Surface>(c).aim_at(ptr<uint16_t>(a[0]), uint16_t(a[1]), uint16_t(a[2]), int32_t(a[3]), true);
    }, 16, true},
    {0x539340, "convert colours of files", {0x8a, 0x41, 0x18, 0x84, 0xc0}, [](Call& c) {
        if (self<sim::Surface>(c).six_green_bits()) sim::convert_from_555(ptr<uint16_t>(c.args[0]), int32_t(c.args[1]));
    }, 8, true},
    native<&sim::Surface::copy>        (0x539380, "copy between surfaces", {0x55, 0x8b, 0xec, 0x83, 0xec}),
    native<&sim::Surface::clear_pixels>(0x539550, "clear surface",         {0x8b, 0xd1, 0x53, 0x56, 0x8b}),
    {0x5395a0, "fill rectangle", {0x8b, 0x44, 0x24, 0x0c, 0x53}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::Surface>(c).fill_pixels(ref<sim::Rect>(a[0]), a[2] ? sim::to_16_bits(a[1]) : uint16_t(a[1]));
    }, 12, true},
    {0x539660, "set clip", {0x8b, 0x41, 0x64, 0x8b, 0x54}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Surface>(c).set_clip(a[0], a[1], a[2], a[3]);
    }, 16, false},
    {0x5396b0, "clip", {0x8b, 0x54, 0x24, 0x04, 0x8b}, [](Call& c) {
        const uint32_t* const a = c.args;
        const sim::Rect r = self<sim::Surface>(c).clip();
        out(a[0], r.left);
        out(a[1], r.top);
        out(a[2], r.right);
        out(a[3], r.bottom);
    }, 16, false},
    native<&sim::Surface::clip_nothing>(0x5396e0, "clip nothing", {0x33, 0xc0, 0x33, 0xd2, 0x66}, false),
    {0x5397e0, "16-bit colour", {0x8a, 0x41, 0x18, 0x84, 0xc0}, [](Call& c) {
        c.r.eax = sim::to_16_bits(uint8_t(c.args[0]), uint8_t(c.args[1]), uint8_t(c.args[2]));
    }, 12, false},
    {0x539840, "16-bit colour",   {0x33, 0xc0, 0x33, 0xd2, 0x8a}, [](Call& c) { c.r.eax = sim::to_16_bits(c.args[0]); }, 4, false},
    {0x539930, "place on window", {0x56, 0x8b, 0x74, 0x24, 0x08}, [](Call& c) {
        auto& r = ref<sim::Rect>(c.args[0]);
        r = self<sim::Surface>(c).on_window(r);
    }, 4, true},
    native<&sim::Surface::add_child>                  (0x539e00, "add child surface",           {0x56, 0x8b, 0xf1, 0x6a, 0x08}),
    native<&sim::Surface::remove_child>               (0x539e20, "remove child surface",        {0x8b, 0x41, 0x50, 0x33, 0xd2}),
    native<&sim::Surface::share_display_with_children>(0x539e70, "share display with children", {0x56, 0x57, 0x8b, 0xf9, 0x8b}),
    {0x539e90, "forget parent surface", {0xc7, 0x41, 0x54, 0x00, 0x00}, [](Call& c) { self<sim::Surface>(c).parent() = nullptr; }, 0, false},
    native<&sim::Surface::new_child>   (0x539ea0, "new child surface", {0x6a, 0xff, 0x68, 0x3b, 0xad}),
    native<&sim::Surface::display_kind>(0x539f00, "kind of display",   {0x8b, 0x51, 0x4c, 0xb8, 0x03}, false),
    native<&sim::Surface::detect_mmx>  (0x539f20, "detect MMX",        {0x55, 0x8b, 0xec, 0x83, 0xec}),
    {0x53de60, "draw line in view", {0x53, 0x55, 0x56, 0x8b, 0x74}, [](Call& c) {
        const auto* const a = ints(c);
        surface(a[0]).draw_line_in_view(a[1], a[2], a[3], a[4], c.args[5], c.args[5]);
    }, 0, true},
    {0x53e140, "draw pixel in view", {0x8b, 0x4c, 0x24, 0x08, 0x56}, [](Call& c) {
        const auto* const a = ints(c);
        surface(a[0]).plot_in_view(a[1], a[2], uint16_t(a[3]));
    }, 0, true},
    {0x53e1e0, "draw line of two colours in view", {0x83, 0xec, 0x08, 0x53, 0x8b}, [](Call& c) {
        const auto* const a = ints(c);
        surface(a[0]).draw_line_in_view(a[1], a[2], a[3], a[4], c.args[5], c.args[6]);
    }, 0, true},
    {0x53e5a0, "draw disc", {0x8b, 0x4c, 0x24, 0x10, 0x83}, [](Call& c) {
        const auto* const a = ints(c);
        surface(a[0]).draw_disc(a[1], a[2], a[3], uint16_t(a[4]));
    }, 0, true},
    // fonts
    {0x535180, "load font", {0x51, 0x53, 0x55, 0x8b, 0x6c}, [](Call& c) {
        const uint32_t* const a = c.args;
        const bool found = self<sim::Font>(c).create(ref<sim::Archives>(a[1]), ptr<char>(a[2]));
        if (a[3]) out(a[3], found ? 0 : kNoFont);
        c.r.eax = c.r.ecx;
    }, 16, true},
    native<&sim::Font::destroy>(0x5354e0, "destroy font", {0x8b, 0x81, 0x60, 0x04, 0x00}),
    {0x535500, "set colour of font", {0x8b, 0x44, 0x24, 0x04, 0x89}, [](Call& c) { self<sim::Font>(c).colour() = c.args[0]; }, 4, false},
    {0x535510, "colour of font",     {0x8b, 0x81, 0xb8, 0x09, 0x00}, [](Call& c) { c.r.eax = self<sim::Font>(c).colour(); }, 0, false},
    native<&sim::Font::set_place_on_baseline>(0x535520, "place text on its baseline", {0x8b, 0x44, 0x24, 0x04, 0x8b}),
    native<&sim::Font::set_place>            (0x535570, "set place of text",          {0x8b, 0x44, 0x24, 0x04, 0x89}),
    {0x5355b0, "pen", {0x8b, 0x54, 0x24, 0x04, 0x8b}, [](Call& c) {
        out(c.args[0], self<sim::Font>(c).x());
        out(c.args[1], self<sim::Font>(c).y());
    }, 8, false},
    {0x5355d0, "set pen", {0x8b, 0x44, 0x24, 0x04, 0x8b}, [](Call& c) {
        self<sim::Font>(c).x() = int32_t(c.args[0]);
        self<sim::Font>(c).y() = int32_t(c.args[1]);
    }, 8, false},
    {0x5355f0, "width of text",   {0x51, 0x56, 0x8b, 0x74, 0x24}, [](Call& c) { c.r.eax = uint32_t(self<sim::Font>(c).width(ptr<char>(c.args[0]))); }, 4, true},
    {0x535650, "width of letter", {0x8b, 0x44, 0x24, 0x04, 0x25}, [](Call& c) {
        c.r.eax = uint32_t(self<sim::Font>(c).width_of(uint8_t(c.args[0])));
    }, 4, false},
    native<&sim::Font::first_width>(0x535690, "width of first letter", {0x33, 0xc0, 0x8d, 0x91, 0x60}, false),
    {0x5356c0, "width of part of text", {0x51, 0x53, 0x55, 0x8b, 0x6c}, [](Call& c) {
        const uint32_t* const a = c.args;
        c.r.eax = uint32_t(self<sim::Font>(c).width(ptr<char>(a[0]), int32_t(a[1]), int32_t(a[2])));
    }, 12, true},
    {0x535740, "draw text", {0x53, 0x55, 0x8b, 0x6c, 0x24}, [](Call& c) {
        self<sim::Font>(c).draw(ref<sim::Surface>(c.args[0]), ptr<const char>(c.args[1]));
    }, 8, true},
    {0x535800, "draw letter", {0x51, 0x8a, 0x44, 0x24, 0x0c}, [](Call& c) { self<sim::Font>(c).draw(ref<sim::Surface>(c.args[0]), char(c.args[1])); }, 8, true},
    native<&sim::Font::draw_pixels>(0x5358d0, "draw pixels of letter", {0x55, 0x8b, 0xec, 0x83, 0xec}),
    native<&sim::Font::break_lines>(0x535c10, "break lines",           {0x83, 0xec, 0x08, 0x89, 0x4c}),
    // palettes
    native<&sim::PaletteSet::find>   (0x535cb0, "find palette",     {0x8b, 0x44, 0x24, 0x04, 0x53}),
    native<&sim::PaletteSet::destroy>(0x535cf0, "destroy palettes", {0x57, 0x8b, 0xf9, 0x83, 0x3f}),
    native<&sim::PaletteSet::at>     (0x535d50, "palette",          {0x8b, 0x44, 0x24, 0x04, 0x85}, false),
    {0x535d70, "create palette", {0x8b, 0x44, 0x24, 0x0c, 0x81}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::Palette>(c).create(uint8_t(a[0]), ptr<uint8_t>(a[1]), a[2]);
        c.r.eax = c.r.ecx;
    }, 12, true},
    native<&sim::Palette::destroy>(0x535e10, "destroy palette", {0x8b, 0x01, 0x85, 0xc0, 0x74}),
    {0x535e20, "write palette", {0x56, 0x8b, 0xf1, 0x83, 0x3e}, [](Call& c) {
        FileStream(c.args[0]).write(self<sim::Palette>(c).file.get(), sim::Palette::kFileBytes);
    }, 4, true},
    {0x48ce70, "recolour palette", {0x83, 0xec, 0x08, 0x8b, 0x44}, [](Call& c) {
        ref<sim::Palette>(c.args[0]).recolour(c.args[1] != 0, int32_t(c.args[2]));
    }, 12, true},
    {0x535e50, "convert palette", {0x53, 0x55, 0x56, 0x8b, 0xf1}, [](Call& c) {
        auto& p = self<sim::Palette>(c);
        if (p.file) p.convert(uint8_t(c.args[0]), p.file.get());
    }, 4, true},
    // pictures
    {0x535fc0, "load picture", {0x81, 0xec, 0x04, 0x01, 0x00}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& p = self<sim::Picture>(c);
        p.vtable() = kPictureVtable;
        const bool found = p.create(ref<sim::Surface>(a[1]), ref<sim::Archives>(a[2]), ptr<char>(a[0]));
        if (a[3]) out(a[3], found ? 0 : kNoPicture);
        c.r.eax = c.r.ecx;
    }, 20, true},
    {0x537230, "create picture", {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& p = self<sim::Picture>(c);
        p.vtable() = kPictureVtable;
        p.create(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]));
        c.r.eax = c.r.ecx;
    }, 12, true},
    {0x537350, "destroy picture", {0x56, 0x8b, 0xf1, 0x8b, 0x46}, [](Call& c) {
        auto& p = self<sim::Picture>(c);
        p.vtable() = kPictureVtable;
        p.destroy();
    }, 0, true},
    native<&sim::Picture::capture_pixels>(0x537390, "capture surface", {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    native<&sim::Picture::clear>         (0x5374b0, "clear picture",   {0x8b, 0xd1, 0x57, 0x33, 0xc9}),
    native<&sim::Picture::draw_pixels>   (0x5374e0, "draw picture",    {0x83, 0xec, 0x0c, 0x53, 0x8b}),
    {0x5376b0, "draw ground of city", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::Picture>(c).draw_ground(ref<sim::Surface>(a[0]), ref<sim::ChangedArea>(a[1]), int32_t(a[2]), int32_t(a[3]), int32_t(a[4]), int32_t(a[5]),
        uint8_t(drawing_ports().daylight()));
    }, 24, true},
    native<&sim::Picture::aim>(0x5377d0, "draw on picture", {0x8b, 0x41, 0x04, 0x8d, 0x14}),
    {0x5377f0, "write picture", {0xb8, 0x30, 0x00, 0x01, 0x00}, [](Call& c) {
        const uint32_t* const a = c.args;
        const addr file = call(kOpen, {a[2], to_guest(std::strcpy(&scratch<char>(kScratchBytes - 4), "wb"))});
        if (file) { FileStream w(file); self<sim::Picture>(c).write_tga(w, a[1]); call(kClose, {file}); }
        c.r.eax = file != 0;
    }, 12, true},

    {0x536ea0, "convert picture to 16 bits", {0x83, 0xec, 0x24, 0x8b, 0x44}, [](Call& c) {
        auto& p = self<sim::Picture>(c);
        p.convert_to_16_bits();
        c.r.eax = to_guest(p.data().get());
    }, 12, true},
    {0x537c30, "colours of picture", {0x8b, 0x41, 0x14, 0x85, 0xc0}, [](Call& c) {
        const auto palette = self<sim::Picture>(c).palette();
        c.r.eax = palette ? to_guest(palette->file.get()) : 0;
    }, 0, false},
    // sprites
    {0x53c710, "create sprite", {0x6a, 0xff, 0x68, 0x58, 0xad}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& s = self<sim::Sprite>(c);
        s.vtable() = kSpriteVtable;
        s.create(int32_t(a[0]), int32_t(a[1]), int32_t(a[2]), int32_t(a[3]), uint8_t(a[4]));
        c.r.eax = c.r.ecx;
    }, 20, true},
    {0x53c7f0, "load sprite", {0x6a, 0xff, 0x68, 0xb3, 0xad}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& s = self<sim::Sprite>(c);
        s.vtable() = kSpriteVtable;
        const auto error = s.create(ref<sim::Surface>(a[0]), ref<sim::Archives>(a[1]), ptr<char>(a[2]), a[4], a[6]);
        if (a[3]) out(a[3], int32_t(error));
        c.r.eax = c.r.ecx;
    }, 28, true},
    native<&sim::Sprite::load>(0x53cea0, "load pixels of sprite", {0x56, 0x8b, 0xf1, 0x8a, 0x46}),
    {0x53cf40, "destroy sprite", {0x6a, 0xff, 0x68, 0xc8, 0xad}, [](Call& c) {
        auto& s = self<sim::Sprite>(c);
        s.vtable() = kSpriteVtable;
        s.destroy();
        s.vtable() = kImageVtable;
    }, 0, true},
    {0x53d040, "size of canvas", {0x8b, 0x41, 0x30, 0x85, 0xc0}, [](Call& c) {
        const sim::Size s = self<sim::Sprite>(c).canvas();
        out(c.args[0], s.width);
        out(c.args[1], s.height);
    }, 8, false},
    {0x53d090, "size of picture", {0x8b, 0x41, 0x30, 0x85, 0xc0}, [](Call& c) {
        const sim::Size s = self<sim::Sprite>(c).picture();
        out(c.args[0], s.width);
        out(c.args[1], s.height);
    }, 8, false},
    {0x53d100, "position of picture", {0xf6, 0x41, 0x04, 0x04, 0x74}, [](Call& c) {
        const sim::Point p = self<sim::Sprite>(c).position();
        out(c.args[0], p.x);
        out(c.args[1], p.y);
    }, 8, false},
    {0x53d140, "set position of picture", {0xf6, 0x41, 0x04, 0x04, 0x74}, [](Call& c) {
        self<sim::Sprite>(c).set_position(int16_t(c.args[0]), int16_t(c.args[1]));
    }, 8, false},
    {0x53d160, "write sprite",            {0x83, 0xec, 0x10, 0x53, 0x55}, [](Call& c) { FileStream w(c.args[1]); self<sim::Sprite>(c).write(w); }, 12, true},
    {0x53d420, "flags of sprite",         {0x33, 0xc0, 0x8a, 0x41, 0x04}, [](Call& c) { c.r.eax = self<sim::Sprite>(c).flags(); }, 0, false},
    {0x53d430, "invisible colour",        {0xf6, 0x41, 0x04, 0x10, 0x74}, [](Call& c) { c.r.eax = uint32_t(self<sim::Sprite>(c).invisible()); }, 0, false},
    native<&sim::Sprite::set_key>(0x53d440, "set invisible colour", {0x8b, 0x44, 0x24, 0x04, 0x89}, false),
    {0x53d460, "pixels and their size", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, [](Call& c) {
        auto& s = self<sim::Sprite>(c);
        c.r.eax = to_guest(s.pixels());
        out(c.args[0], s.data_bytes());
    }, 4, false},
    native<&sim::Sprite::pixels>(0x53d480, "pixels", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, false),
    {0x53d4a0, "palette of sprite",   {0x8b, 0x41, 0x20, 0xc3, 0x90}, [](Call& c) { c.r.eax = to_guest(self<sim::Sprite>(c).palette().get()); }, 0, false},
    {0x53d570, "draw sprite", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Sprite>(c).draw(surface(a[0]), a[1], a[2]);
    }, 12, true},
    {0x53d600, "draw sprite in view", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Sprite>(c).draw_in_view(surface(a[0]), area(a[1]), a[2], a[3], a[4]);
    }, 20, true},
    {0x53d650, "light up view", {0x56, 0x8b, 0xf1, 0x8a, 0x46}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Sprite>(c).light_up(surface(a[0]), area(a[1]), a[2], a[3]);
    }, 16, true},
    native<&sim::Sprite::cast_shadow>            (0x53d690, "cast shadow in view",       {0x8b, 0x44, 0x24, 0x0c, 0x8b}),
    native<&sim::Sprite::fill_pixels>            (0x53d6c0, "fill sprite",               {0x56, 0x8b, 0xf1, 0x57, 0x8a}),
    native<&sim::Sprite::lies_on>                (0x53d720, "sprite lies on mask",       {0x51, 0x53, 0x55, 0x56, 0x8b}),
    native<&sim::Sprite::make_turned_copy>       (0x53d840, "turn sprite",               {0x55, 0x8b, 0xec, 0x83, 0xec}),
    native<&sim::Sprite::hide_every_second_pixel>(0x53dd90, "hide every second pixel",   {0x83, 0xec, 0x08, 0x55, 0x8b}),
    native<&sim::Image::capture>                 (0x53a270, "capture surface in sprite", {0x51, 0x53, 0x55, 0x8b, 0xe9}),
    {0x53a3c0, "fill with colour", {0x55, 0x8b, 0xec, 0x57, 0x8b}, [](Call& c) {
        std::fill_n(ptr<uint16_t>(c.args[0]), c.args[2], uint16_t(c.args[1]));
    }, 0, true},
    native<&sim::Image::pixel>(0x53a3f0, "pixel of image", {0x83, 0xec, 0x08, 0x53, 0x55}),
    {0x53a780, "draw image", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const auto* const a = ints(c);
        auto& i = self<sim::Image>(c);
        i.draw(surface(a[0]), ptr<uint8_t>(c.args[1]), ptr<uint16_t>(c.args[2]), a[3], a[4], a[5] == -1 ? i.row_bytes() : a[5], a[6] == -1 ? i.rows() : a[6]);
    }, 28, true},
    {0x53b300, "draw image in view", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Image>(c).draw_in_view(surface(a[0]), area(a[1]), ptr<uint8_t>(c.args[2]), ptr<uint16_t>(c.args[3]), a[4], a[5], uint8_t(a[6]));
    }, 28, true},
    {0x53b8f0, "draw figure in view", {0x55, 0x8b, 0xec, 0x81, 0xec}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Image>(c).draw_figure(surface(a[0]), ptr<uint8_t>(c.args[1]), ptr<uint16_t>(c.args[2]), a[3], a[4], sim::Image::Figure(a[5]),
        sim::to_16_bits(c.args[6]));
    }, 28, true},
    {0x53bf00, "light up view", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Image>(c).light_up(surface(a[0]), area(a[1]), ptr<uint8_t>(c.args[2]), a[3], a[4]);
    }, 20, true},
    {0x53c130, "show view", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const auto* const a = ints(c);
        self<sim::Sprite>(c).compose(surface(a[0]), area(a[1]), ptr<uint8_t>(c.args[2]), a[3], a[4], a[5]);
    }, 24, true},
    // animations
    {0x532c40, "load animations", {0x6a, 0xff, 0x68, 0x87, 0xac}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& s = self<sim::AnimationSet>(c);
        s.vtable() = sim::host().vtable(sim::Class::AnimationSet);
        const bool found = s.create(surface(int32_t(a[0])), ref<sim::Archives>(a[1]), ptr<char>(a[2]), a[4]);
        if (a[3]) out(a[3], found ? 0 : kNoAnimations);
        c.r.eax = c.r.ecx;
    }, 20, true},
    {0x5335f0, "destroy animations", {0x6a, 0xff, 0x68, 0xa8, 0xac}, [](Call& c) {
        auto& s = self<sim::AnimationSet>(c);
        s.destroy();
        s.vtable() = kImageVtable;
    }, 0, true},
    {0x5343d0, "draw animation", {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::AnimationSet>(c).draw(ref<sim::Surface>(a[0]), int32_t(a[1]), number(c, 2), number(c, 4));
    }, 24, true},
    {0x5344e0, "draw animation in view", {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::AnimationSet>(c).draw_in_view(ref<sim::Surface>(a[0]), ref<sim::ChangedArea>(a[1]), int32_t(a[2]), number(c, 3), number(c, 5),
        sim::Image::Figure(a[7]), a[8]);
    }, 36, true},
    {0x5346a0, "light up view with animation", {0x56, 0x57, 0x8b, 0x7c, 0x24}, [](Call& c) {
        const uint32_t* const a = c.args;
        self<sim::AnimationSet>(c).light_up(ref<sim::Surface>(a[0]), ref<sim::ChangedArea>(a[1]), int32_t(a[2]), number(c, 3), number(c, 5));
    }, 28, true},
    native<&sim::AnimationSet::covers>(0x534880, "animation covers pixel", {0x8b, 0x44, 0x24, 0x04, 0x56}),
};
constexpr Replacement kMapDrawing[] = {
    native<&sim::SpriteLibrary::create_view>(0x4ea230, "create view", {0x6a, 0xff, 0x68, 0x86, 0x9e}),
    {0x4e64c0, "create sprite library", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) {
        auto& l = self<sim::SpriteLibrary>(c);
        l.create(ref<sim::Archives>(c.args[0]));
        l.vtable() = kLibraryVtable;
        c.r.eax = c.r.ecx;
    }, 4, true},
    {0x4e9e30, "destroy sprite library", {0x6a, 0xff, 0x68, 0x5e, 0x9e}, [](Call& c) {
        auto& l = self<sim::SpriteLibrary>(c);
        l.vtable() = kLibraryVtable;
        l.destroy();
    }, 0, true},
    {0x4ea440, "load sprite library",    {0x64, 0xa1, 0x00, 0x00, 0x00}, [](Call& c) { self<sim::SpriteLibrary>(c).load(); c.r.eax = 1; }, 0, true},
    native<&sim::SpriteLibrary::compose>(0x4ea400, "show view", {0xa1, 0x50, 0x0a, 0x58, 0x00}),
    {0x4ed980, "cells of view", {0x8b, 0x44, 0x24, 0x18, 0x53}, [](Call& c) {
        const uint32_t* const a = c.args;
        const auto w = map(c).walk(ref<sim::Rect>(a[0]));
        out(a[1], w.column);
        out(a[2], w.row);
        out(a[3], w.last_column);
        out(a[4], w.last_row);
        out(a[5], w.row_is_next);
    }, 24, true},
    native<&sim::Map::draw_links> (0x4edbf0, "draw links of node",  {0x83, 0xec, 0x10, 0x53, 0x55}),
    native<&sim::Map::draw_graph> (0x4edc90, "draw graph",          {0x83, 0xec, 0x18, 0x53, 0x55}),
    native<&sim::Map::draw_sprite>(0x4ede90, "draw sprite on cell", {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Map::light_up>   (0x4edee0, "light up cell",       {0x56, 0x57, 0x8b, 0x7c, 0x24}),
    native<&sim::Map::draw_lights>(0x4edf30, "draw lights of cell", {0x53, 0x55, 0x56, 0x8b, 0x74}),
    {0x4ee010, "draw layer of cell", {0x83, 0xec, 0x2c, 0x53, 0x55}, [](Call& c) {
        map(c).draw_layer(ref<sim::Cell>(c.args[1]), int32_t(c.args[2]), sim::Map::Depth(c.args[0]));
    }, 12, true},
    native<&sim::Map::draw_marks>(0x4ee370, "draw marks of cell", {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    native<&sim::Map::draw_dirt> (0x4ee6d0, "draw dirt on cell",  {0x55, 0x8b, 0xec, 0x83, 0xe4}),
    {0x4ee840, "draw figures on cell", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) {
        const uint32_t* const a = c.args;
        auto& cell = ref<sim::Cell>(a[1]);
        if (a[0]) return map(c).collect_figures(cell);
        map(c).draw_figures(cell, sim::Image::Figure(a[2]));
        if (a[3] && drawing_ports().zoom() != 2) map(c).forget_figures(cell);
    }, 16, true},
    {0x4ef1c0, "put figures on cells", {0x83, 0xec, 0x48, 0x33, 0xc0}, [](Call& c) { map(c).put_figures_on_cells(c.args[0]); }, 4, true},
    native<&sim::Map::collect_changes>(0x4ef4f0, "collect changes of view", {0x83, 0xec, 0x70, 0x53, 0x55}),
    {0x4ef9e0, "draw map",                          {0x83, 0xec, 0x50, 0x53, 0x55}, [](Call& c) { map(c).draw(ref<sim::Rect>(c.args[3])); }, 16, true},
    {0x4899d0, "draw ranges", {0x83, 0xec, 0x10, 0x8b, 0x44}, [](Call& c) { sim::draw_ranges(self<sim::Game>(c), ref<sim::Map>(c.args[1])); }, 24, true},
    {0x4f3510, "draw range", {0x55, 0x8b, 0xec, 0x83, 0xe4}, [](Call& c) {
        const uint32_t* const a = c.args;
        map(c).draw_range(int32_t(a[4]), int32_t(a[5]), int32_t(a[6]), int32_t(a[7]));
        c.r.eax = int32_t(a[6]) > 0;
    }, 32, true},
    {0x4f4400, "draw shadows into picture of city", {0x6a, 0xff, 0x68, 0x6e, 0xa0}, [](Call& c) { map(c).bake_ground(ptr<sim::Rect>(c.args[1])); }, 8, true},
    {0x4f4960, "darken picture of city", {0x83, 0xec, 0x18, 0x53, 0x55}, [](Call& c) { map(c).darken_ground(ref<sim::Picture>(c.args[2])); }, 16, true},
    {0x4f4ae0, "draw shadow", {0x55, 0x8b, 0xec, 0x83, 0xec}, [](Call& c) {
        const uint32_t* const a = c.args;
        ref<sim::Sprite>(a[0]).darken(*map(c).canvas(), int32_t(a[1]), int32_t(a[2]));
    }, 12, true},
    native<&sim::Map::draw_shadows>(0x4f4cf0, "draw shadows", {0x83, 0xec, 0x3c, 0x53, 0x56}),
};
} // namespace
sim::DrawingPorts& drawing_ports() { return g_drawing; }
std::span<const Replacement> drawing_functions() { return kDrawing; }
std::span<const Replacement> map_drawing_functions() { return kMapDrawing; }
void connect_drawing() {
    for (Seam* const s : {&g_draw, &g_draw_in_view, &g_draw_figure, &g_draw_letter, &g_turn, &g_compose, &g_ground, &g_bake, &g_darken, &g_recolour, &g_left,
        &g_right, &g_clear, &g_fill, &g_show,
                          &g_fill_sprite, &g_checkered, &g_draw_picture, &g_capture, &g_destroy_sprite, &g_destroy_picture,
                          &g_destroy_animations}) s->connect();
}
void install_drawing() {
    set_system_ports();
    sim::set_drawing_ports(g_drawing);
    install(kDrawing);
    install(kMapDrawing);
    connect_drawing();
}
} // namespace pc2::port
