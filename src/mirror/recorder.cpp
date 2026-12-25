// Hooks on the game's drawing functions. Every handler runs the original first and then notes what it did; pixels are
// copied out of guest memory only the first time an image is seen, or when the drawing cannot be described otherwise.
#include "core/log.h"
#include "mirror/internal.h"
#include "runtime/guest.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <unordered_map>
#include <utility>
#include <x86intrin.h>

namespace pc2::mirror {
using guest::addr, guest::ref, guest::ptr;
namespace {
struct Site { addr at; const char* name; guest::Handler handler; uint32_t pops, length; uint8_t bytes[10]; addr original = 0; };
enum Id { kSprite, kGlyph, kPicture, kCopy, kClear, kFill, kSpriteFill, kRotate, kChecker, kSpriteDtor, kAniDtor, kPictureDtor, kCapture, kFilm,
          kLine, kCanvasFill, kDisc, kBullet, kSliderBake, kCursorDraw, kCursorErase, kDrawGame, kRecolour,
          kIsoView, kIsoGround, kIsoSprite, kIsoMode, kIsoCompose, kBake, kBakeBlock, kCount };
extern Site g_sites[kCount];

// ---- guest objects (docs/draw-hooks.md) -------------------------------------------------------------
struct Ctx {
    addr a;
    addr pixels() const { return ref<addr>(a + 0x28); }
    int w() const { return ref<uint16_t>(a + 0x1a); }
    int h() const { return ref<uint16_t>(a + 0x1c); }
    int pitch() const { return ref<int>(a + 0x20); }
    bool direct_draw() const { return ref<int>(a + 0x14) != 0; }
    Box clip() const { return {ref<int>(a + 4), ref<int>(a + 0xc), ref<int>(a + 8), ref<int>(a + 0x10)}; }
};
constexpr addr kSpriteVtable = 0x55c82c, kBufferWidth = 0x571958, kBufferHeight = 0x57195c, kZoom = 0x580a50;

// ---- what is known about guest memory ----------------------------------------------------------------
struct Variant { addr palette; uint64_t palette_print; ImagePtr image; };
struct Source { uint64_t print = 0; size_t size = 0; bool live = false; std::vector<Variant> variants; };
struct Canvas { int w = 0, h = 0; bool pristine = false; uint16_t color = 0; uint64_t captured = 0; /* print of a screen copy */ };
struct Recolour { int variant; addr master; };

std::mutex g_mutex; // everything below; never held while guest code runs
std::unordered_map<addr, Source> g_sources;
std::unordered_map<addr, std::vector<addr>> g_owned;
std::unordered_map<addr, Canvas> g_canvases;
std::unordered_map<addr, Recolour> g_recolours;
std::unordered_map<addr, int> g_distrust;
std::vector<Cmd> g_cmds;
std::vector<GroundUpdate> g_ground;
addr g_frame = 0, g_primary = 0, g_iso_canvas = 0;
uint64_t g_cycles = 0, g_draws = 0, g_uploads = 0;
double g_ms_per_cycle = 0;

std::atomic<bool> g_active = false, g_redraw = false;
std::filesystem::path g_art_dir;                // set before g_active
thread_local bool t_iso = false, t_quiet = false; // inside the iso renderer / inside the sprite cursor
thread_local std::vector<Cmd> t_iso_cmds;
thread_local uint64_t t_iso_cycles = 0;

// Time spent in a handler outside the original function.
struct Timer {
    uint64_t start = __rdtsc(), sum = 0;
    void pause() { sum += __rdtsc() - start; }
    void resume() { start = __rdtsc(); }
};

uint32_t original(Id id, guest::Call& c) {
    const Site& s = g_sites[id];
    uint32_t r = 0;
    const uint32_t* a = c.args;
    switch (s.pops / 4) {
    case 0: r = guest::thiscall(s.original, c.r.ecx, {}); break;
    case 1: r = guest::thiscall(s.original, c.r.ecx, {a[0]}); break;
    case 2: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1]}); break;
    case 3: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1], a[2]}); break;
    case 4: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1], a[2], a[3]}); break;
    case 5: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1], a[2], a[3], a[4]}); break;
    case 6: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1], a[2], a[3], a[4], a[5]}); break;
    case 7: r = guest::thiscall(s.original, c.r.ecx, {a[0], a[1], a[2], a[3], a[4], a[5], a[6]}); break;
    }
    c.r.eax = r;
    return r;
}

// ---- copying images -----------------------------------------------------------------------------------
uint64_t mix(uint64_t h, uint64_t v) { h = (h ^ v) * 0x9e3779b97f4a7c15u; return h ^ h >> 29; }
uint64_t load64(const uint8_t* p) { uint64_t v; std::memcpy(&v, p, 8); return v; }
uint64_t print_bytes(const uint8_t* p, size_t n) { // samples; full changes of content always hit one of them
    uint64_t h = n;
    if (n < 40) { for (size_t i = 0; i < n; ++i) h = mix(h, p[i]); return h; }
    for (const size_t at : {size_t(0), n / 4, n / 2, n / 4 * 3, n - 8}) h = mix(h, load64(p + at));
    return h;
}
uint64_t print_palette(addr entries) {
    const uint8_t* p = ptr<uint8_t>(entries);
    uint64_t a = 1, b = 2;
    for (int i = 0; i < 512; i += 16) { a = mix(a, load64(p + i)); b = mix(b, load64(p + i + 8)); }
    return a ^ b;
}
size_t encoded_size(const uint8_t* p, int w, int h, uint8_t flags, uint8_t bpp, uint16_t key) {
    const size_t unit = bpp / 8;
    if (!(flags & (formats::kAlpha | formats::kRle))) return size_t(w) * size_t(h) * unit;
    const bool alpha = flags & formats::kAlpha;
    const uint8_t* q = p;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w;) {
            const uint32_t v = unit == 1 ? *q : ref<uint16_t>(guest::to_guest(q));
            q += unit;
            if (alpha ? v == 0 : v == key) { x += unit == 1 ? *q : ref<uint16_t>(guest::to_guest(q)); q += unit; }
            else { if (alpha) q += unit; ++x; }
        }
    return size_t(q - p);
}
size_t glyph_size(const uint8_t* p, int w, int h) {
    const uint8_t* q = p;
    for (int y = 0; y < h; ++y) for (int x = 0; x < w;) if (*q++) ++x; else x += *q++;
    return size_t(q - p);
}

struct Shape { int w, h; uint8_t flags, bpp; uint16_t key; bool glyph = false; };
// The image at `data`, copied when it is new or has changed. Lock held.
ImagePtr image_at(addr owner, addr data, addr palette, const Shape& s) {
    if (s.w <= 0 || s.h <= 0 || s.w > 8192 || s.h > 8192) return {};
    auto [it, fresh] = g_sources.try_emplace(data);
    Source& source = it->second;
    if (fresh) g_owned[owner].push_back(data);
    const uint8_t* bytes = ptr<uint8_t>(data);
    const uint64_t palette_print = palette ? print_palette(palette) : 0;
    if (!source.variants.empty()) {
        const Image& m = *source.variants.front().image;
        if (m.w != s.w || m.h != s.h || m.flags != s.flags || m.bpp != s.bpp || m.key != s.key || print_bytes(bytes, source.size) != source.print)
            source.variants.clear();
    }
    for (Variant& v : source.variants)
        if (v.palette == palette && v.palette_print == palette_print) return v.image;
    auto m = std::make_shared<Image>();
    m->w = s.w; m->h = s.h; m->flags = s.flags; m->bpp = s.bpp; m->key = s.key; m->glyph = s.glyph; m->guest = data;
    if (source.variants.empty()) {
        source.size = s.glyph ? glyph_size(bytes, s.w, s.h) : encoded_size(bytes, s.w, s.h, s.flags, s.bpp, s.key);
        source.print = print_bytes(bytes, source.size);
    }
    m->bytes.assign(bytes, bytes + source.size);
    if (palette) {
        std::memcpy(m->palette.data(), ptr(palette), 512);
        m->palette_565 = ref<uint8_t>(palette + 0x204) != 0;
        if (const auto r = g_recolours.find(palette); r != g_recolours.end() && r->second.variant != 6) {
            m->recolour = r->second.variant;
            m->bgr.assign(ptr<uint8_t>(r->second.master), ptr<uint8_t>(r->second.master) + 768);
        }
    }
    if (source.variants.size() >= 16) source.variants.erase(source.variants.begin());
    source.variants.push_back({palette, palette_print, m});
    return m;
}
std::shared_ptr<Pixels> copy_pixels(addr base, int pitch, Box b) {
    auto p = std::make_shared<Pixels>();
    p->w = b.w(); p->h = b.h();
    p->px.resize(size_t(p->w) * size_t(p->h));
    const uint16_t* from = ptr<uint16_t>(base) + b.t * pitch + b.l;
    for (int y = 0; y < p->h; ++y) std::memcpy(p->px.data() + y * p->w, from + y * pitch, size_t(p->w) * 2);
    return p;
}

// ---- destinations ---------------------------------------------------------------------------------------
Cmd& push(Cmd::Op op, addr target) { Cmd& c = g_cmds.emplace_back(); c.op = op; c.target = target; return c; }
void drop(addr data) { // the memory no longer holds what we know. Lock held
    if (!data) return;
    g_sources.erase(data);
    if (g_canvases.erase(data)) push(Cmd::Drop, data);
    if (g_iso_canvas == data) g_iso_canvas = 0;
}
void push_base(addr pixels, int w, int h, int pitch) {
    Cmd& c = push(Cmd::Base, pixels);
    c.w = w; c.h = h;
    c.pixels = copy_pixels(pixels, pitch, {0, 0, w, h});
}
// Some code writes into a freshly filled sprite without a drawing function (gradients, tooltip borders).
void settle(addr pixels, Canvas& k) {
    if (!k.pristine) return;
    k.pristine = false;
    const uint16_t* p = ptr<uint16_t>(pixels);
    const size_t n = size_t(k.w) * size_t(k.h);
    if (std::all_of(p, p + n, [c = k.color](uint16_t v) { return v == c; })) return;
    push_base(pixels, k.w, k.h, k.w);
}
// Call before the original draws. Returns the destination address, or 0 when it is not mirrored. Lock held.
addr target_of(Ctx c) {
    const addr p = c.pixels();
    if (!p) return 0;
    if (c.direct_draw()) {
        if (p == g_primary) return 0;
        g_frame = p;
        return p;
    }
    auto it = g_canvases.find(p);
    if (it == g_canvases.end()) {
        if (c.w() <= 0 || c.h() <= 0) return 0;
        g_sources.erase(p);
        if (g_iso_canvas == p) g_iso_canvas = 0;
        g_canvases[p] = {c.w(), c.h(), false, 0};
        push_base(p, c.w(), c.h(), c.pitch());
    } else { it->second.captured = 0; settle(p, it->second); }
    return p;
}
Box bounds(Ctx c) { return c.clip() & Box{0, 0, c.w(), c.h()}; }
void push_patch(addr target, Ctx c, Box b) {
    b = b & bounds(c);
    if (b.empty()) return;
    Cmd& cmd = push(Cmd::Patch, target);
    cmd.x = b.l; cmd.y = b.t; cmd.clip = b;
    cmd.pixels = copy_pixels(c.pixels(), c.pitch(), b);
    ++g_uploads;
}
// A one-colour shape: the pixels in b that now have that colour.
void push_stamp(addr target, Ctx c, Box b, uint16_t color) {
    b = b & bounds(c);
    if (b.empty()) return;
    Cmd& cmd = push(Cmd::Patch, target);
    cmd.x = b.l; cmd.y = b.t; cmd.clip = b;
    cmd.pixels = copy_pixels(c.pixels(), c.pitch(), b);
    const uint16_t other = uint16_t(~color);
    for (uint16_t& p : cmd.pixels->px) if (p != color) p = other;
    cmd.key = other;
}
// Draws `source` (a canvas, the iso canvas or anything else in 16-bit raw form). Returns false when it is unknown. Lock held.
bool push_surface(addr target, Ctx c, addr source, int x, int y, Box clip, int key) {
    if (const auto it = g_canvases.find(source); it != g_canvases.end()) {
        const Canvas& k = it->second;
        if (k.captured && k.captured != (print_bytes(ptr<uint8_t>(source), size_t(k.w) * size_t(k.h) * 2) | 1)) { drop(source); return false; } // 0x406910 turns its copy grey
        settle(source, it->second);
        Cmd& cmd = push(Cmd::Surface, target);
        cmd.source = source; cmd.x = x; cmd.y = y; cmd.clip = clip; cmd.key = key;
        return true;
    }
    if (source != g_iso_canvas) return false;
    clip = clip & bounds(c) & Box{x, y, x + ref<int>(kBufferWidth), y + ref<int>(kBufferHeight)};
    if (clip.empty()) return true;
    Cmd& cmd = push(Cmd::Surface, target);
    cmd.source = source; cmd.x = x; cmd.y = y; cmd.clip = clip; cmd.key = -1;
    cmd.pixels = copy_pixels(c.pixels(), c.pitch(), clip);
    return true;
}
uint16_t color_565(uint32_t c) { return uint16_t(((c & 0xf8) << 5 | (c >> 8 & 0xf8)) << 3 | (c >> 19 & 31)); }
bool distrusted(addr data) { const auto i = g_distrust.find(data); return i != g_distrust.end() && i->second > 3; }

// The timer thread draws the small map while the main thread shows it. Changing the pixels and recording that is one step for other threads,
// or a copy in between is recorded in the wrong order. Hooked functions call each other, and none of them waits for another thread.
std::recursive_mutex g_drawing;
struct Locked { // handler bookkeeping around the original call
    std::unique_lock<std::recursive_mutex> drawing{g_drawing};
    std::unique_lock<std::mutex> lock{g_mutex};
    Timer t;
    template <class F> void around(F&& f) { t.pause(); lock.unlock(); f(); lock.lock(); t.resume(); }
    ~Locked() { t.pause(); g_cycles += t.sum; }
};

// ---- 16-bit drawing ---------------------------------------------------------------------------------------
Shape sprite_shape(addr s, int stride = -1, int height = -1) {
    const uint8_t bpp = ref<uint8_t>(s + 5);
    if (stride == -1) stride = ref<int16_t>(s + 6);
    if (height == -1) height = ref<int16_t>(s + 8);
    const uint8_t flags = ref<uint8_t>(s + 4);
    return {bpp > 8 ? stride / 2 : stride, height, uint8_t(flags & ~formats::kOffset), bpp, uint16_t(ref<uint32_t>(s + 0x1c))};
}
void h_sprite(guest::Call& c) { // 0x53a780 (ctx, data, palette, x, y, stride, height)
    const addr self = c.r.ecx, data = c.args[1], palette = c.args[2];
    const Ctx ctx{c.args[0]};
    if (t_quiet || !data || !ctx.pixels()) { original(kSprite, c); return; }
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kSprite, c); });
    if (!target) return;
    ++g_draws;
    const Shape s = sprite_shape(self, int(c.args[5]), int(c.args[6]));
    int x = int(c.args[3]), y = int(c.args[4]);
    if (ref<uint8_t>(self + 4) & formats::kOffset) { x += ref<int16_t>(self + 0xa); y += ref<int16_t>(self + 0xc); }
    const Box clip = ctx.clip() & Box{x, y, x + s.w, y + s.h};
    if (clip.empty()) return;
    if (s.bpp == 16 && !(s.flags & (formats::kAlpha | formats::kRle)) && push_surface(target, ctx, data, x, y, clip, s.flags & formats::kKeyed ? s.key : -1)) return;
    const auto it = g_sources.find(data);
    if ((it != g_sources.end() && it->second.live) || distrusted(data)) return push_patch(target, ctx, clip);
    const ImagePtr m = image_at(self, data, s.bpp == 8 ? palette : 0, s);
    if (!m) return push_patch(target, ctx, clip);
    if (ref<addr>(self) == kSpriteVtable && data == ref<addr>(self + 0x30) && !m->upright && ref<addr>(self + 0x2c))
        m->upright = image_at(self, ref<addr>(self + 0x2c), s.bpp == 8 ? palette : 0, sprite_shape(self));
    Cmd& cmd = push(Cmd::Draw, target);
    cmd.image = m; cmd.x = x; cmd.y = y; cmd.clip = clip;
}
void h_glyph(guest::Call& c) { // 0x5358d0 (ctx, data, width * 2, height, x, y)
    const addr font = c.r.ecx, data = c.args[1];
    const Ctx ctx{c.args[0]};
    if (t_quiet || !data || !ctx.pixels()) { original(kGlyph, c); return; }
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kGlyph, c); });
    if (!target) return;
    ++g_draws;
    const Shape s{int(c.args[2]) / 2, int(c.args[3]), 0, 4, 0, true};
    const int x = ref<int>(font + 0x9a0) + int(c.args[4]), y = ref<int>(font + 0x9a4) + int(c.args[5]);
    const Box clip = ctx.clip() & Box{x, y, x + s.w, y + s.h};
    if (clip.empty()) return;
    const ImagePtr m = image_at(font, data, 0, s);
    if (!m) return push_patch(target, ctx, clip);
    const uint32_t color = ref<uint32_t>(font + 0x9b8);
    Cmd& cmd = push(Cmd::Glyph, target);
    cmd.image = m; cmd.x = x; cmd.y = y; cmd.clip = clip;
    cmd.color = color_565(color);
    cmd.tint = uint16_t((color >> 3 & 31) << 10 | (color >> 11 & 31) << 5 | (color >> 19 & 31));
}
void h_picture(guest::Call& c) { // 0x5374e0 (ctx, dx, dy, w, h, sx, sy)
    const addr self = c.r.ecx;
    const Ctx ctx{c.args[0]};
    if (t_quiet || !ctx.pixels()) { original(kPicture, c); return; }
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kPicture, c); });
    if (!target) return;
    ++g_draws;
    // The same clipping steps as the original: a left or top clip replaces the source offset instead of adding to it.
    const int pw = ref<int>(self + 4), ph = ref<int>(self + 8), bpp = ref<uint8_t>(self + 0x10);
    int dx = int(c.args[1]), dy = int(c.args[2]), w = int(c.args[3]), h = int(c.args[4]), sx = int(c.args[5]), sy = int(c.args[6]);
    if (sx < 0) { dx -= sx; sx = 0; }
    if (sy < 0) { dy -= sy; sy = 0; }
    if (w < 0) { w = pw - sx; h = ph - sy; } else { w = std::min(w, pw - sx); h = std::min(h, ph - sy); }
    const Box k = ctx.clip();
    if (dx < k.l) { sx = k.l - dx; w -= sx; dx = k.l; }
    w = std::min(w, k.r - dx);
    if (dy < k.t) { sy = k.t - dy; h -= sy; dy = k.t; }
    h = std::min(h, k.b - dy);
    if (w <= 0 || h <= 0 || bpp > 16) return;
    const Box clip{dx, dy, dx + w, dy + h};
    const addr data = ref<addr>(self + 0x18);
    if (bpp > 8 && push_surface(target, ctx, data, dx - sx, dy - sy, clip, -1)) return;
    const auto it = g_sources.find(data);
    if ((it != g_sources.end() && it->second.live) || distrusted(data)) return push_patch(target, ctx, clip);
    const addr palette = ref<addr>(self + 0x14);
    const ImagePtr m = image_at(self, data, bpp == 8 && palette ? palette + 4 : 0, {pw, ph, 0, uint8_t(bpp == 8 ? 8 : 16), 0});
    if (!m) return push_patch(target, ctx, clip);
    Cmd& cmd = push(Cmd::Draw, target);
    cmd.image = m; cmd.x = dx - sx; cmd.y = dy - sy; cmd.clip = clip;
}
void h_copy(guest::Call& c) { // 0x539380 (x, y, w, h, source ctx, sx, sy)
    const Ctx ctx{c.r.ecx}, from{c.args[4]};
    if (t_quiet || !ctx.pixels() || !from.pixels()) { original(kCopy, c); return; }
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kCopy, c); });
    if (!target) return;
    ++g_draws;
    const int x = int(c.args[0]), y = int(c.args[1]), sx = int(c.args[5]), sy = int(c.args[6]);
    const Box clip = ctx.clip() & Box{x, y, x + int(c.args[2]), y + int(c.args[3])} & Box{x - sx, y - sy, x - sx + from.w(), y - sy + from.h()};
    if (clip.empty()) return;
    if (!push_surface(target, ctx, from.pixels(), x - sx, y - sy, clip, -1)) push_patch(target, ctx, clip);
}
void push_fill(addr target, Box b, uint16_t color) {
    if (b.empty()) return;
    Cmd& cmd = push(Cmd::Fill, target);
    cmd.clip = b; cmd.color = color;
}
void h_clear(guest::Call& c) { // 0x539550
    const Ctx ctx{c.r.ecx};
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kClear, c); });
    if (target) push_fill(target, {0, 0, ctx.w(), ctx.h()}, 0);
}
void h_fill(guest::Call& c) { // 0x5395a0 (RECT*, color, is_colorref)
    const Ctx ctx{c.r.ecx};
    if (!ctx.pixels()) { original(kFill, c); return; }
    const int* r = ptr<int>(c.args[0]);
    const Box b = Box{r[0], r[1], r[2], r[3]} & bounds(ctx);
    const uint16_t color = c.args[2] ? color_565(c.args[1]) : uint16_t(c.args[1]);
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kFill, c); });
    if (target) push_fill(target, b, color);
}
void h_sprite_fill(guest::Call& c) { // 0x53d6c0 (color or -1 = key)
    const addr self = c.r.ecx;
    Locked l;
    l.around([&] { original(kSpriteFill, c); });
    const addr data = ref<addr>(self + 0x2c);
    if (!data) return;
    const Shape s = sprite_shape(self);
    if (s.bpp != 16) { drop(data); return; }
    g_sources.erase(data);
    if (g_iso_canvas == data) g_iso_canvas = 0;
    const uint16_t color = ref<uint16_t>(data);
    g_canvases[data] = {s.w, s.h, true, color};
    Cmd& cmd = push(Cmd::Base, data);
    cmd.w = s.w; cmd.h = s.h; cmd.color = color;
}
void h_line(guest::Call& c) { // 0x521790 (x0, y0, x1, y1, brush*) on a canvas gadget
    const Ctx ctx{ref<addr>(c.r.ecx + 0x68)};
    const uint32_t* brush = ptr<uint32_t>(c.args[4]);
    if (brush[0] != 0 || !ctx.pixels()) { original(kLine, c); return; } // sprite brushes arrive through h_sprite
    const uint16_t color = uint16_t(brush[2]);
    const int x0 = int(c.args[0]), y0 = int(c.args[1]), x1 = int(c.args[2]), y1 = int(c.args[3]);
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { original(kLine, c); });
    if (target) push_stamp(target, ctx, {std::min(x0, x1), std::min(y0, y1), std::max(x0, x1) + 1, std::max(y0, y1) + 1}, color);
}
void h_canvas_fill(guest::Call& c) { // 0x5219a0 (l, t, r, b, colorref): columns l..r-1, rows t..b
    const Ctx ctx{ref<addr>(c.r.ecx + 0x68)};
    const addr sprite = ref<addr>(c.r.ecx + 0x60);
    Locked l;
    const addr target = ctx.pixels() && ref<addr>(sprite + 0x2c) == ctx.pixels() ? target_of(ctx) : 0;
    l.around([&] { original(kCanvasFill, c); });
    if (!target) { drop(ref<addr>(sprite + 0x2c)); return; }
    push_fill(target, {std::max(int(c.args[0]), 0), std::max(int(c.args[1]), 0), std::min(int(c.args[2]), ctx.w() - 1), std::min(int(c.args[3]), ctx.h() - 1) + 1}, color_565(c.args[4]));
}
void round_shape(Id id, guest::Call& c, uint16_t color) { // (ctx, x, y, radius, color)
    const Ctx ctx{c.args[0]};
    const int x = int(c.args[1]), y = int(c.args[2]), r = int(c.args[3]) + 1;
    const std::initializer_list<uint32_t> args = {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4]};
    Locked l;
    const addr target = target_of(ctx);
    l.around([&] { c.r.eax = guest::call(g_sites[id].original, args); });
    if (target) push_stamp(target, ctx, {x - r, y - r, x + r + 1, y + r + 1}, color);
}
void h_disc(guest::Call& c) { round_shape(kDisc, c, uint16_t(c.args[4])); }           // 0x53e5a0 cdecl
void h_bullet(guest::Call& c) { round_shape(kBullet, c, color_565(c.args[4])); }      // 0x52d1c0 stdcall

void h_slider_bake(guest::Call& c) { // 0x52a440 mixes drawing with pixel loops: use the finished sprite as it is
    original(kSliderBake, c);
    Locked l;
    if (const addr sprite = ref<addr>(c.r.ecx + 0x344)) drop(ref<addr>(sprite + 0x2c));
}

// ---- lifetime ------------------------------------------------------------------------------------------------
void h_rotate(guest::Call& c) { original(kRotate, c); Locked l; drop(ref<addr>(c.r.ecx + 0x30)); }
void h_checker(guest::Call& c) { const addr s = c.r.ecx; original(kChecker, c); Locked l; drop(ref<addr>(s + 0x2c)); drop(ref<addr>(s + 0x30)); }
void h_sprite_dtor(guest::Call& c) {
    { Locked l; drop(ref<addr>(c.r.ecx + 0x2c)); drop(ref<addr>(c.r.ecx + 0x30)); g_owned.erase(c.r.ecx); }
    original(kSpriteDtor, c);
}
void h_ani_dtor(guest::Call& c) {
    {
        Locked l;
        if (const auto it = g_owned.find(c.r.ecx); it != g_owned.end()) {
            const std::vector<addr> all = std::move(it->second);
            g_owned.erase(it);
            for (const addr a : all) drop(a);
        }
    }
    original(kAniDtor, c);
}
void h_picture_dtor(guest::Call& c) {
    {
        Locked l;
        const addr data = ref<addr>(c.r.ecx + 0x18);
        drop(data);
        g_owned.erase(c.r.ecx);
        if (ref<uint8_t>(c.r.ecx + 0x10) == 8 && data) { auto& g = g_ground.emplace_back(); g.picture = data; g.drop = true; }
    }
    original(kPictureDtor, c);
}
void h_capture(guest::Call& c) { // 0x537390 (ctx, x, y): the picture becomes a copy of that part of ctx
    const addr self = c.r.ecx, data = ref<addr>(self + 0x18);
    const Ctx ctx{c.args[0]};
    const int x = int(c.args[1]), y = int(c.args[2]), w = ref<int>(self + 4), h = ref<int>(self + 8);
    original(kCapture, c);
    Locked l;
    drop(data);
    if (!ctx.direct_draw() || ctx.pixels() != g_frame || !data || x < 0 || y < 0 || x + w > ctx.w() || y + h > ctx.h()) return;
    g_canvases[data] = {w, h, false, 0, print_bytes(ptr<uint8_t>(data), size_t(w) * size_t(h) * 2) | 1};
    Cmd& cmd = push(Cmd::Capture, data);
    cmd.source = g_frame; cmd.x = x; cmd.y = y; cmd.w = w; cmd.h = h;
}
void h_film(guest::Call& c) { // 0x52bbc0: the decoder writes a new picture
    const addr picture = ref<addr>(c.r.ecx + 0x54);
    original(kFilm, c);
    if (!picture) return;
    Locked l;
    const addr data = ref<addr>(picture + 0x18);
    if (g_canvases.erase(data)) push(Cmd::Drop, data);
    Source& s = g_sources[data];
    s.live = true;
    s.variants.clear();
}
void h_recolour(guest::Call& c) { // 0x48ce70 (palette object, is_565, variant)
    const addr palette = c.args[0];
    const int variant = int(c.args[2]);
    original(kRecolour, c);
    Locked l;
    g_recolours[palette + 4] = {variant, ref<addr>(palette)};
}

// ---- frame level ---------------------------------------------------------------------------------------------
void h_cursor_draw(guest::Call& c) { // 0x51ebf0 (ctx, x, y, RECT*)
    const addr self = c.r.ecx;
    const Ctx ctx{c.args[0]};
    t_quiet = true;
    const uint32_t shown = original(kCursorDraw, c);
    t_quiet = false;
    const addr sprite = ref<addr>(self);
    if (!shown || !sprite || !ctx.direct_draw()) return;
    Locked l;
    // After the call +0xc/+0x10 hold the position including the sprite's own offset.
    const addr rotated = ref<addr>(sprite + 0x30), data = rotated ? rotated : ref<addr>(sprite + 0x2c);
    const bool swapped = rotated && ref<uint8_t>(sprite + 0x37);
    const Shape s = swapped ? sprite_shape(sprite, ref<int16_t>(sprite + 8), ref<int16_t>(sprite + 6)) : sprite_shape(sprite);
    const ImagePtr m = image_at(sprite, data, s.bpp == 8 ? ref<addr>(sprite + 0x28) : 0, s);
    if (!m) return;
    if (rotated && !m->upright) m->upright = image_at(sprite, ref<addr>(sprite + 0x2c), s.bpp == 8 ? ref<addr>(sprite + 0x28) : 0, sprite_shape(sprite));
    Cmd& cmd = push(Cmd::Cursor, ctx.pixels());
    cmd.image = m; cmd.x = ref<int>(self + 0xc); cmd.y = ref<int>(self + 0x10);
}
void h_cursor_erase(guest::Call& c) { // 0x51eb50
    t_quiet = true;
    original(kCursorErase, c);
    t_quiet = false;
    if (ref<int>(c.r.ecx + 0x18) != 0) return; // still on the screen
    Locked l;
    push(Cmd::CursorOff, g_frame);
}
void h_draw_game(guest::Call& c) { // 0x526100
    if (g_redraw.exchange(false)) guest::thiscall(0x526e50, c.r.ecx, {}); // marks the whole screen as changed
    original(kDrawGame, c);
}

// ---- iso view (3 bytes per pixel, timer thread) -----------------------------------------------------------------
Cmd& iso_push(Cmd::Op op) { Cmd& c = t_iso_cmds.emplace_back(); c.op = op; return c; }
void h_iso_view(guest::Call& c) {
    t_iso = true;
    t_iso_cmds.clear();
    t_iso_cycles = 0;
    // Redraw the whole view, not only the parts the game marked. It misses some changed decorations, which then show
    // pieces of two pictures; complete frames also spare the replay the row-wise clipping.
    ref<int>(c.r.ecx + 0xf4) = 1;
    original(kIsoView, c);
    t_iso = false;
}
void h_iso_ground(guest::Call& c) { // 0x5376b0 (ctx, spans, sx, sy, 0, 0)
    original(kIsoGround, c);
    if (!t_iso) return;
    Cmd& cmd = iso_push(Cmd::Ground);
    cmd.source = ref<addr>(c.r.ecx + 0x18); cmd.x = int(c.args[2]); cmd.y = int(c.args[3]);
}
ImagePtr iso_image(addr self, addr data, addr palette, int& x, int& y) {
    if (ref<uint8_t>(self + 4) & formats::kOffset) { x += ref<int16_t>(self + 0xa); y += ref<int16_t>(self + 0xc); }
    const Shape s = sprite_shape(self);
    if (x + s.w <= 0 || y + s.h <= 0) return {};
    std::lock_guard l(g_mutex);
    return image_at(self, data, s.bpp == 8 ? palette : 0, s);
}
void h_iso_sprite(guest::Call& c) { // 0x53b300 (ctx, spans, data, palette, x, y, light)
    original(kIsoSprite, c);
    if (!t_iso || !c.args[2]) return;
    Timer t;
    int x = int(c.args[4]), y = int(c.args[5]);
    if (ImagePtr m = iso_image(c.r.ecx, c.args[2], c.args[3], x, y)) {
        Cmd& cmd = iso_push(Cmd::Draw);
        cmd.image = std::move(m); cmd.x = x; cmd.y = y;
    }
    t.pause();
    t_iso_cycles += t.sum;
}
void h_iso_mode(guest::Call& c) { // 0x53b8f0 (ctx, data, palette, x, y, mode, colorref)
    original(kIsoMode, c);
    const int mode = int(c.args[5]);
    if (!t_iso || !c.args[1] || mode < -1 || mode > 2) return; // -2 changes only light
    Timer t;
    int x = int(c.args[3]), y = int(c.args[4]);
    if (mode == 1) { // outline of hidden people: which pixels were written depends on what covers them
        const Ctx ctx{c.args[0]};
        if (ref<uint8_t>(c.r.ecx + 4) & formats::kOffset) { x += ref<int16_t>(c.r.ecx + 0xa); y += ref<int16_t>(c.r.ecx + 0xc); }
        const Shape s = sprite_shape(c.r.ecx);
        const Box b = Box{x, y, x + s.w, y + s.h} & Box{0, 0, ctx.w(), ctx.h()};
        const uint16_t color = color_565(c.args[6]), other = uint16_t(~color);
        if (!b.empty()) {
            auto m = std::make_shared<Image>();
            m->w = b.w(); m->h = b.h(); m->flags = formats::kKeyed; m->bpp = 16; m->key = other;
            m->bytes.resize(size_t(m->w) * size_t(m->h) * 2);
            auto* to = reinterpret_cast<uint16_t*>(m->bytes.data());
            bool any = false;
            for (int yy = b.t; yy < b.b; ++yy) {
                const uint8_t* from = ptr<uint8_t>(ctx.pixels()) + yy * ctx.pitch() + b.l * 3;
                for (int xx = b.l; xx < b.r; ++xx, from += 3) {
                    const bool hit = uint16_t(from[0] | from[1] << 8) == color;
                    any |= hit;
                    *to++ = hit ? color : other;
                }
            }
            if (any) { Cmd& cmd = iso_push(Cmd::Draw); cmd.image = std::move(m); cmd.x = b.l; cmd.y = b.t; }
        }
    } else if (ImagePtr m = iso_image(c.r.ecx, c.args[1], c.args[2], x, y)) {
        Cmd& cmd = iso_push(mode < 0 ? Cmd::Draw : mode == 0 ? Cmd::Marker : Cmd::Reveal);
        cmd.image = std::move(m); cmd.x = x; cmd.y = y;
    }
    t.pause();
    t_iso_cycles += t.sum;
}
void h_iso_compose(guest::Call& c) { // 0x4ea400
    const addr iso = c.r.ecx;
    if (t_iso && ref<addr>(iso + 0x2f880)) { // the main thread may show the canvas at any moment from here on
        const addr canvas = ref<addr>(ref<addr>(iso + 0x2f880) + 0x28);
        std::lock_guard l(g_mutex);
        if (g_canvases.erase(canvas)) push(Cmd::Drop, canvas);
        g_sources.erase(canvas);
        g_iso_canvas = canvas;
    }
    original(kIsoCompose, c);
    if (!t_iso) return;
    Timer t;
    const addr buffer = ref<addr>(iso + 0x2f884), canvas = ref<addr>(iso + 0x2f880);
    if (!buffer || !canvas) return;
    IsoBatch b;
    b.zoom = ref<int>(kZoom); b.w = ref<int>(kBufferWidth); b.h = ref<int>(kBufferHeight);
    b.canvas = ref<addr>(canvas + 0x28);
    const int stride = ref<int16_t>(buffer + 6), step = 3 << b.zoom;
    if (!b.canvas || stride < b.w * step || ref<int16_t>(buffer + 8) < b.h << b.zoom) return;
    b.color.resize(size_t(b.w) * size_t(b.h));
    b.light.resize(b.color.size());
    const uint8_t* rows = ptr<uint8_t>(ref<addr>(buffer + 0x2c));
    uint16_t* color = b.color.data();
    uint8_t* light = b.light.data();
    for (int y = 0; y < b.h; ++y) {
        const uint8_t* p = rows + (y << b.zoom) * stride;
        for (int x = 0; x < b.w; ++x, p += step) { std::memcpy(color++, p, 2); *light++ = p[2]; }
    }
    b.cmds = std::move(t_iso_cmds);
    t_iso_cmds.reserve(b.cmds.size() + 64);
    const uint64_t draws = b.cmds.size();
    {
        std::lock_guard l(g_mutex);
        b.ground = std::move(g_ground);
        g_ground.clear();
    }
    submit(std::move(b));
    t.pause();
    add_record_time(double(t.sum + t_iso_cycles) * g_ms_per_cycle, draws, 0);
}

// ---- shadows baked into the city picture ---------------------------------------------------------------------------
void h_bake(guest::Call& c) { // 0x4f4400
    const addr view = c.r.ecx, picture = ref<addr>(view + 0x70);
    if (picture && ref<int>(view + 0x1015c) && ref<uint8_t>(picture + 0x10) == 8) { // first bake: still as shipped
        auto m = std::make_shared<Image>();
        const addr data = ref<addr>(picture + 0x18), palette = ref<addr>(picture + 0x14) + 4;
        m->w = ref<int>(picture + 4); m->h = ref<int>(picture + 8); m->bpp = 8; m->guest = data;
        m->bytes.assign(ptr<uint8_t>(data), ptr<uint8_t>(data) + size_t(m->w) * size_t(m->h));
        std::memcpy(m->palette.data(), ptr(palette), 512);
        m->palette_565 = ref<uint8_t>(palette + 0x204) != 0;
        std::lock_guard l(g_mutex);
        GroundUpdate& g = g_ground.emplace_back();
        g.picture = data;
        g.base = std::move(m);
    }
    original(kBake, c);
}
void h_bake_block(guest::Call& c) { // 0x4f4960 (x, y, mask picture, shades)
    const addr view = c.r.ecx, picture = ref<addr>(view + 0x70), mask = c.args[2];
    original(kBakeBlock, c);
    if (!picture) return;
    const int pw = ref<int>(picture + 4), ph = ref<int>(picture + 8), mw = ref<int>(mask + 4), mh = ref<int>(mask + 8);
    const int x = ref<int>(view + 0xc) * ref<int>(0x571960) - ref<int>(view + 0x2c) - 0x100 + ref<int>(view + 0x24);
    const int y = ref<int>(view + 0x10) * ref<int>(0x571964) - ref<int>(view + 0x30) - 0x80 + ref<int>(view + 0x28);
    const Box b = Box{x, y, x + mw, y + mh} & Box{0, 0, pw, ph};
    if (b.empty()) return;
    GroundUpdate g;
    g.picture = ref<addr>(picture + 0x18);
    g.x = b.l; g.y = b.t; g.w = b.w(); g.h = b.h();
    g.index.resize(size_t(g.w) * size_t(g.h));
    g.shade.resize(g.index.size());
    const uint8_t *from = ptr<uint8_t>(g.picture) + b.t * pw + b.l, *shade = ptr<uint8_t>(ref<addr>(mask + 0x18)) + (b.t - y) * mw + (b.l - x);
    for (int r = 0; r < g.h; ++r) {
        std::memcpy(g.index.data() + r * g.w, from + r * pw, size_t(g.w));
        std::memcpy(g.shade.data() + r * g.w, shade + r * mw, size_t(g.w));
    }
    std::lock_guard l(g_mutex);
    g_ground.push_back(std::move(g));
}

Site g_sites[kCount] = {
    {0x53a780, "draw_sprite", h_sprite, 0x1c, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x28}},
    {0x5358d0, "draw_glyph", h_glyph, 0x18, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x24}},
    {0x5374e0, "draw_picture", h_picture, 0x1c, 6, {0x83, 0xec, 0x0c, 0x53, 0x8b, 0xd9}},
    {0x539380, "copy_ctx", h_copy, 0x1c, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x24}},
    {0x539550, "clear_ctx", h_clear, 0, 7, {0x8b, 0xd1, 0x53, 0x56, 0x8b, 0x72, 0x28}},
    {0x5395a0, "fill_rect", h_fill, 0xc, 5, {0x8b, 0x44, 0x24, 0x0c, 0x53}},
    {0x53d6c0, "fill_sprite", h_sprite_fill, 4, 7, {0x56, 0x8b, 0xf1, 0x57, 0x8a, 0x46, 0x39}},
    {0x53d840, "rotate_sprite", h_rotate, 4, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x14}},
    {0x53dd90, "checker_sprite", h_checker, 0, 6, {0x83, 0xec, 0x08, 0x55, 0x8b, 0xe9}},
    {0x53cf40, "destroy_sprite", h_sprite_dtor, 0, 7, {0x6a, 0xff, 0x68, 0xc8, 0xad, 0x55, 0x00}},
    {0x5335f0, "destroy_animation", h_ani_dtor, 0, 7, {0x6a, 0xff, 0x68, 0xa8, 0xac, 0x55, 0x00}},
    {0x537350, "destroy_picture", h_picture_dtor, 0, 6, {0x56, 0x8b, 0xf1, 0x8b, 0x46, 0x18}},
    {0x537390, "capture_ctx", h_capture, 0xc, 5, {0x51, 0x53, 0x55, 0x8b, 0xe9}},
    {0x52bbc0, "film_frame", h_film, 8, 9, {0x56, 0x8b, 0xf1, 0x8b, 0x86, 0xb8, 0x00, 0x00, 0x00}},
    {0x521790, "canvas_line", h_line, 0x14, 5, {0x83, 0xec, 0x08, 0x53, 0x55}},
    {0x5219a0, "canvas_fill", h_canvas_fill, 0x14, 5, {0x83, 0xec, 0x08, 0x53, 0x55}},
    {0x53e5a0, "disc", h_disc, 0, 7, {0x8b, 0x4c, 0x24, 0x10, 0x83, 0xec, 0x3c}},
    {0x52d1c0, "bullet", h_bullet, 0x14, 7, {0x83, 0xec, 0x24, 0x8b, 0x44, 0x24, 0x38}},
    {0x52a440, "bake_slider", h_slider_bake, 0, 6, {0x55, 0x8b, 0xec, 0x83, 0xe4, 0xf8}},
    {0x51ebf0, "draw_cursor", h_cursor_draw, 0x10, 6, {0x64, 0xa1, 0x00, 0x00, 0x00, 0x00}},
    {0x51eb50, "erase_cursor", h_cursor_erase, 8, 6, {0x83, 0xec, 0x08, 0x56, 0x8b, 0xf1}},
    {0x526100, "draw_game", h_draw_game, 0, 7, {0x56, 0x8b, 0xf1, 0x57, 0x83, 0xcf, 0xff}},
    {0x48ce70, "recolour", h_recolour, 0xc, 7, {0x83, 0xec, 0x08, 0x8b, 0x44, 0x24, 0x0c}},
    {0x4ef9e0, "iso_view", h_iso_view, 0x10, 5, {0x83, 0xec, 0x50, 0x53, 0x55}},
    {0x5376b0, "iso_ground", h_iso_ground, 0x18, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x18}},
    {0x53b300, "iso_sprite", h_iso_sprite, 0x1c, 6, {0x55, 0x8b, 0xec, 0x83, 0xec, 0x30}},
    {0x53b8f0, "iso_mode", h_iso_mode, 0x1c, 9, {0x55, 0x8b, 0xec, 0x81, 0xec, 0x24, 0x02, 0x00, 0x00}},
    {0x4ea400, "iso_compose", h_iso_compose, 0, 5, {0xa1, 0x50, 0x0a, 0x58, 0x00}},
    {0x4f4400, "bake_ground", h_bake, 8, 7, {0x6a, 0xff, 0x68, 0x6e, 0xa0, 0x55, 0x00}},
    {0x4f4960, "bake_block", h_bake_block, 0x10, 5, {0x83, 0xec, 0x18, 0x53, 0x55}},
};
} // namespace

bool install(const Options& o, std::string& error) {
    if (guest::has_program()) for (const Site& s : g_sites)
        if (const uint32_t jump = guest::is_hooked(s.at) ? 5 : 0; std::memcmp(ptr(s.at + jump), s.bytes + jump, s.length - jump) != 0) { error = std::format("unexpected code at {:#x} ({})", s.at, s.name); return false; }
    if (!start_replay(o)) { error = "the replay thread did not start"; return false; }
    // Cycle counter rate, for the cost figures only.
    const auto t0 = std::chrono::steady_clock::now();
    const uint64_t c0 = __rdtsc();
    while (std::chrono::steady_clock::now() - t0 < std::chrono::milliseconds(2)) {}
    g_ms_per_cycle = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / double(__rdtsc() - c0);
    for (Site& s : g_sites) {
        s.original = guest::hook(s.at, s.name, s.handler, s.at == 0x53e5a0 ? 0 : s.pops, s.length);
        if (!s.original) { error = std::format("cannot hook {:#x}", s.at); return false; }
    }
    g_art_dir = o.art_dir;
    g_active = true;
    return true;
}

std::vector<ScenePicture> scene(const std::string& name) {
    static std::mutex mutex;
    std::lock_guard l(mutex);
    if (!g_active || g_art_dir.empty()) return {};
    static const auto scenes = read_scenes(g_art_dir);
    const auto found = scenes.find(name);
    if (found == scenes.end()) return {};
    std::vector<ScenePicture> out;
    std::vector<uint64_t> hashes;
    for (const SceneArt& s : found->second) {
        formats::Image png;
        std::string error;
        if (!read_png(g_art_dir / s.base, png, error)) { log::warn(log::Cat::Resources, "scene {}: {}: {}", name, s.base, error); return {}; }
        if (png.width != int(s.art.w) || png.height != int(s.art.h)) { log::warn(log::Cat::Resources, "scene {}: {} has the wrong size", name, s.base); return {}; }
        ScenePicture p{int(s.art.x), int(s.art.y), png.width, png.height, {}};
        p.pixels.reserve(png.rgba.size());
        for (const uint32_t c : png.rgba) { // nearest level of each channel
            const auto level = [&](int shift, uint32_t top) { return ((c >> shift & 255) * top + 127) / 255; };
            p.pixels.push_back(uint16_t(level(0, 31) << 11 | level(8, 63) << 5 | level(16, 31)));
        }
        Image m; // as h_picture will see it
        m.w = p.w; m.h = p.h; m.bpp = 16;
        const auto* bytes = reinterpret_cast<const uint8_t*>(p.pixels.data());
        m.bytes.assign(bytes, bytes + p.pixels.size() * 2);
        decode(m);
        hashes.push_back(m.hash);
        out.push_back(std::move(p));
    }
    for (size_t i = 0; i < out.size(); ++i) replace_image(hashes[i], found->second[i].art.file);
    return out;
}

void publish_frame(const uint16_t* pixels, int w, int h, int pitch) {
    if (!g_active) return;
    UiBatch b;
    double ms;
    uint64_t draws, uploads;
    {
        Locked l;
        g_primary = guest::to_guest(pixels);
        if (g_frame == g_primary) g_frame = 0;
        b.frame = g_frame; b.w = w; b.h = h;
        b.cmds = std::move(g_cmds);
        g_cmds.clear();
        g_cmds.reserve(b.cmds.size() + 64);
        b.picture = take_buffer(size_t(w) * size_t(h));
        for (int y = 0; y < h; ++y) std::memcpy(b.picture.data() + y * w, pixels + y * pitch, size_t(w) * 2);
        ms = double(g_cycles) * g_ms_per_cycle;
        draws = std::exchange(g_draws, 0); uploads = std::exchange(g_uploads, 0);
        g_cycles = 0;
    }
    add_record_time(ms, draws, uploads);
    submit(std::move(b));
}

void request_full_redraw() { g_redraw = true; }
void distrust(uint32_t data) {
    std::lock_guard l(g_mutex);
    ++g_distrust[data];
    drop(data);
}
} // namespace pc2::mirror
