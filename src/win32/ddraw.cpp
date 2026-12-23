// DirectDraw 1 as used by the game (docs/rendering-analysis.md, section 1): one flip chain of RGB565 system-memory
// surfaces. Surfaces keep a fixed address, because the game draws through lpSurface after Unlock.
#include "mirror/mirror.h"
#include "win32/internal.h"
#include <algorithm>
#include <array>

namespace pc2::win32 {
namespace {
constexpr uint32_t DD_OK = 0, DDERR_UNSUPPORTED = 0x80004001, DDERR_INVALIDPARAMS = 0x80070057, E_NOINTERFACE = 0x80004002;
struct WinRect { int32_t left, top, right, bottom; };
struct Surface { addr pixels = 0; int w = 0, h = 0; bool primary = false; addr back = 0; };
struct Desc { uint32_t size, flags, height, width, pitch, back_buffers, mips, alpha, reserved; addr surface; uint32_t keys[8]; uint32_t pf[8]; uint32_t caps; };
static_assert(sizeof(Desc) == 0x6c && offsetof(Desc, surface) == 0x24 && offsetof(Desc, caps) == 0x68);

addr g_dd_vtable = 0, g_surface_vtable = 0, g_clipper_vtable = 0;

uint32_t add_ref(ComObject* o) { return ++o->refs; }
void pixel_format(uint32_t* pf) { const uint32_t v[8] = {32, 0x40 /* RGB */, 0, 16, 0xf800, 0x07e0, 0x001f, 0}; std::memcpy(pf, v, sizeof v); }
void present(const Surface& s) {
    mirror::publish_frame(ptr<uint16_t>(s.pixels), s.w, s.h, s.w);
    g_host->present({ptr<uint16_t>(s.pixels), s.w, s.h, s.w});
}

addr new_surface(int w, int h, bool primary) {
    auto* s = new Surface{alloc_pages(size_t(w) * size_t(h) * 2 + 64 * 1024), w, h, primary, 0};
    return make_com_object(g_surface_vtable, s);
}
uint32_t surface_release(ComObject* o) {
    if (--o->refs) return o->refs;
    auto* s = reinterpret_cast<Surface*>(o->host);
    if (s->back) surface_release(ptr<ComObject>(s->back));
    free_pages(s->pixels, size_t(s->w) * size_t(s->h) * 2 + 64 * 1024);
    delete s;
    guest::free(to_guest(o));
    return 0;
}
Surface& surface(ComObject* o) { return *reinterpret_cast<Surface*>(o->host); }

void copy(Surface& d, int dx, int dy, const Surface& s, WinRect r) {
    dx -= std::min(r.left, 0); dy -= std::min(r.top, 0);
    r.left = std::max(r.left, 0); r.top = std::max(r.top, 0);
    if (dx < 0) { r.left -= dx; dx = 0; }
    if (dy < 0) { r.top -= dy; dy = 0; }
    const int w = std::min({r.right, s.w}) - r.left, h = std::min({r.bottom, s.h}) - r.top;
    const int cw = std::min(w, d.w - dx), ch = std::min(h, d.h - dy);
    if (cw <= 0 || ch <= 0) return;
    const uint16_t* from = ptr<uint16_t>(s.pixels) + r.top * s.w + r.left;
    uint16_t* to = ptr<uint16_t>(d.pixels) + dy * d.w + dx;
    for (int y = 0; y < ch; ++y) std::memmove(to + y * d.w, from + y * s.w, size_t(cw) * 2);
}
void fill_desc(const Surface& s, Desc* d) {
    d->flags = 0x1 | 0x2 | 0x4 | 0x8 | 0x1000; // caps, height, width, pitch, pixel format
    d->height = uint32_t(s.h); d->width = uint32_t(s.w); d->pitch = uint32_t(s.w * 2);
    d->surface = s.pixels;
    d->caps = s.primary ? 0x218 : 0x14;
    pixel_format(d->pf);
}

uint32_t s_Blt(ComObject* self, const WinRect* dst, ComObject* src, const WinRect* from, uint32_t flags, const uint32_t* fx) {
    Surface& d = surface(self);
    const WinRect all{0, 0, d.w, d.h};
    const WinRect to = dst ? *dst : all;
    if (flags & 0x400) { // DDBLT_COLORFILL
        const uint16_t c = uint16_t(fx[20]);
        for (int y = std::max(to.top, 0); y < std::min(to.bottom, d.h); ++y)
            std::fill(ptr<uint16_t>(d.pixels) + y * d.w + std::max(to.left, 0), ptr<uint16_t>(d.pixels) + y * d.w + std::max(std::min(to.right, d.w), std::max(to.left, 0)), c);
    } else if (src) copy(d, to.left, to.top, surface(src), from ? *from : WinRect{0, 0, surface(src).w, surface(src).h});
    if (d.primary) present(d);
    return DD_OK;
}
uint32_t s_BltFast(ComObject* self, uint32_t x, uint32_t y, ComObject* src, const WinRect* from, uint32_t) {
    if (!src) return DDERR_INVALIDPARAMS;
    Surface& d = surface(self);
    copy(d, int(x), int(y), surface(src), from ? *from : WinRect{0, 0, surface(src).w, surface(src).h});
    if (d.primary) present(d);
    return DD_OK;
}
uint32_t s_Flip(ComObject* self, ComObject*, uint32_t) {
    // Copying instead of swapping keeps the previous picture in the back buffer, which the game expects anyway
    // because it copies the dirty rectangle back right after the flip.
    Surface& front = surface(self);
    if (!front.back) return DDERR_INVALIDPARAMS;
    const Surface& back = surface(ptr<ComObject>(front.back));
    std::memcpy(ptr(front.pixels), ptr(back.pixels), size_t(front.w) * size_t(front.h) * 2);
    present(front);
    return DD_OK;
}
uint32_t s_GetAttachedSurface(ComObject* self, const uint32_t*, addr* out) {
    const addr b = surface(self).back;
    *out = b;
    if (!b) return 0x887600ff; // DDERR_NOTFOUND
    add_ref(ptr<ComObject>(b));
    return DD_OK;
}
uint32_t s_GetPixelFormat(ComObject*, uint32_t* pf) { pixel_format(pf); return DD_OK; }
uint32_t s_GetSurfaceDesc(ComObject* self, Desc* d) { fill_desc(surface(self), d); return DD_OK; }
uint32_t s_Lock(ComObject* self, const WinRect*, Desc* d, uint32_t, uint32_t) { fill_desc(surface(self), d); return DD_OK; }
uint32_t s_Unlock(ComObject*, uint32_t) { return DD_OK; }
uint32_t s_Restore(ComObject*) { return DD_OK; }
uint32_t s_IsLost(ComObject*) { return DD_OK; }
uint32_t s_SetClipper(ComObject*, ComObject* c) { if (c) add_ref(c); return DD_OK; }

uint32_t plain_release(ComObject* o) { if (--o->refs) return o->refs; guest::free(to_guest(o)); return 0; }
uint32_t c_SetHWnd(ComObject*, uint32_t, uint32_t) { return DD_OK; }

uint32_t d_CreateClipper(ComObject*, uint32_t, addr* out, uint32_t) { *out = make_com_object(g_clipper_vtable, nullptr); return DD_OK; }
uint32_t d_CreateSurface(ComObject*, const Desc* d, addr* out, uint32_t) {
    const bool primary = d->caps & 0x200;
    const int w = primary || !(d->flags & 4) ? g_options.screen_width : int(d->width);
    const int h = primary || !(d->flags & 2) ? g_options.screen_height : int(d->height);
    const addr s = new_surface(w, h, primary);
    if (primary && d->flags & 0x20 && d->back_buffers) surface(ptr<ComObject>(s)).back = new_surface(w, h, false);
    log::info(Cat::Compat, "DirectDraw surface {}x{}{}", w, h, primary ? " (primary)" : "");
    *out = s;
    return DD_OK;
}
uint32_t d_GetCaps(ComObject*, uint32_t* driver, uint32_t* hel) {
    for (uint32_t* c : {driver, hel}) if (c) { const uint32_t size = c[0]; std::memset(c + 1, 0, size - 4); c[15] = c[16] = 64u << 20; }
    return DD_OK;
}
uint32_t d_RestoreDisplayMode(ComObject*) { return DD_OK; }
uint32_t d_SetCooperativeLevel(ComObject*, uint32_t, uint32_t) { return DD_OK; }
uint32_t d_SetDisplayMode(ComObject*, uint32_t w, uint32_t h, uint32_t bpp) { log::debug(Cat::Compat, "SetDisplayMode {}x{}x{}", w, h, bpp); return DD_OK; }
uint32_t d_GetVerticalBlankStatus(ComObject*, uint32_t* v) { *v = 1; return DD_OK; }

uint32_t query(ComObject*, const uint32_t*, addr* out) { *out = 0; return E_NOINTERFACE; }
void unsupported(Call& c) { log::warn(Cat::Compat, "unsupported DirectDraw method {}", c.name); c.r.eax = DDERR_UNSUPPORTED; }

template <size_t N> addr table(const char* what, const std::array<uint32_t, N>& arg_counts, std::initializer_list<std::pair<uint32_t, addr>> known) {
    std::array<addr, N> v{};
    for (auto [offset, thunk] : known) v[offset / 4] = thunk;
    for (size_t i = 0; i < N; ++i) if (!v[i]) v[i] = make_thunk(what, &unsupported, arg_counts[i] * 4);
    return make_vtable(v);
}
uint32_t DirectDrawCreate(uint32_t, addr* out, uint32_t) { *out = make_com_object(g_dd_vtable, nullptr); return DD_OK; }
} // namespace

void register_ddraw() {
#define M(fn) stdcall_thunk<fn>(#fn)
    // Argument counts (including this) of every slot, so that an unexpected call still pops correctly.
    g_dd_vtable = table<23>("IDirectDraw", {3, 1, 1, 1, 4, 4, 4, 3, 5, 5, 1, 3, 2, 3, 2, 2, 2, 2, 2, 1, 3, 4, 3},
        {{0x00, M(query)}, {0x04, M(add_ref)}, {0x08, M(plain_release)}, {0x10, M(d_CreateClipper)}, {0x18, M(d_CreateSurface)}, {0x2c, M(d_GetCaps)}, {0x44, M(d_GetVerticalBlankStatus)},
         {0x4c, M(d_RestoreDisplayMode)}, {0x50, M(d_SetCooperativeLevel)}, {0x54, M(d_SetDisplayMode)}});
    g_surface_vtable = table<36>("IDirectDrawSurface", {3, 1, 1, 2, 2, 6, 4, 6, 3, 3, 4, 3, 3, 2, 2, 3, 2, 2, 3, 2, 2, 2, 2, 3, 1, 5, 2, 1, 2, 3, 3, 2, 2, 6, 2, 3},
        {{0x00, M(query)}, {0x04, M(add_ref)}, {0x08, M(surface_release)}, {0x14, M(s_Blt)}, {0x1c, M(s_BltFast)}, {0x2c, M(s_Flip)}, {0x30, M(s_GetAttachedSurface)}, {0x54, M(s_GetPixelFormat)},
         {0x58, M(s_GetSurfaceDesc)}, {0x60, M(s_IsLost)}, {0x64, M(s_Lock)}, {0x6c, M(s_Restore)}, {0x70, M(s_SetClipper)}, {0x80, M(s_Unlock)}});
    g_clipper_vtable = table<9>("IDirectDrawClipper", {3, 1, 1, 4, 2, 3, 2, 3, 3}, {{0x00, M(query)}, {0x04, M(add_ref)}, {0x08, M(plain_release)}, {0x20, M(c_SetHWnd)}});
#undef M
    PC2_EXPORT("ddraw", DirectDrawCreate);
}
} // namespace pc2::win32
