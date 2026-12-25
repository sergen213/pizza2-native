// Wider city and restaurant views on the original 600-line screen. Layout, addresses and limits of the art:
// docs/widescreen-analysis.md. The idea of resolving a grid corner from the cell's address and of clearing the bare
// margins of a restaurant comes from Jodkas Patch (MIT, see THIRD_PARTY_NOTICES.md).
#include "game/game.h"
#include <algorithm>
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>
#include "core/log.h"
#include "game/internal.h"
#include "game/widescreen_layout.h"
#include "sim/list.h"
#include "sim/lock.h"

namespace pc2::game {
using namespace guest;
namespace {
struct Rect { int32_t left, top, right, bottom; };

// ---- objects of the verified build (docs/rendering-analysis.md, 2.6) ---------------------------------------------
constexpr uint32_t kGameCities = 4, kGameNextScene = 0x2dc, kGameCity = 0x2f4, kGameMap = 0x2fc, kGameMinimap = 0x2dac;
constexpr uint32_t kMenuLock = 0x1c8, kMenuRedraw = 0x238, kMenuWidth = 0x270;
constexpr uint32_t kWindowRect = 8, kWindowContent = 0x18, kWindowSkin = 0x94, kWindowRedraw = 0xe0, kWindowGadgets = 0xec, kWindowGadgetCount = 0xf0, kWindowPicture = 0x138;
constexpr uint32_t kGadgetId = 4, kGadgetRect = 0x28, kGadgetX = 0x38, kGadgetY = 0x3c, kGadgetSprite = 0x94;
constexpr uint32_t kContextClip = 4 /* left, right, top, bottom */, kContextWidth = 0x1a, kContextPitch = 0x20, kContextPixels = 0x28;
constexpr addr kScreenWidth = 0x574734, kViewWidth = 0x571950, kBaseViewWidth = 0x571958, kIsoColumns = 0x571960;
constexpr uint32_t kPictureWidth = 4, kPictureHeight = 8, kPictureBits = 0x10, kPicturePalette = 0x14, kPicturePixels = 0x18;
constexpr addr kSpriteDraw = 0x53d570, kIsoSpriteDraw = 0x53d600, kPictureDraw = 0x5374e0;
constexpr uint32_t kZoomBar = 0x1f4e, kZoomBarText = 0x1f4f;
constexpr int kTopOfStatusBar = 551;
constexpr uint32_t kWholePicture = uint32_t(-9999);     // as width and height

int g_width = 800;                       // logical width of the wide screens
bool g_wide = false;                     // main guest thread: the open scene uses the whole width
std::atomic<bool> g_shown_wide{false};   // the same for the last picture handed to the application
addr g_flip, g_scene_change, g_open_view, g_create_window, g_set_zoom, g_max_zoom, g_map_limits, g_can_place;

// Pizza editor, statistics and computer page (scenes 5 to 7) fill the wide screen only with art for what lies around
// and behind their content. The content stands in the middle of the space left of the sidebar.
struct Backing { addr picture; int x, y; }; // x, y on the original 800x600 screen
struct Page {
    const std::vector<Backing>* art = nullptr; // null: the open scene is not such a page
    int scene = 0;
    addr window = 0;                     // main window
    addr background = 0;                 // its picture or sprite, 800x600 with the sidebar and the status bar
    addr city = 0;                       // sprite of the city on the computer page; the art shows it already
    addr arch = 0;                       // sprite of the brick arch
} g_page;
SceneLoader g_load_scene;
addr g_create_picture_window, g_add_gadget, g_gadget_position, g_gadget_rect, g_move_gadget, g_fits_dough, g_drop_new, g_drop_editor, g_show_loading;

int dx() { return g_width - 800; }
int content_shift() { return dx() / 2; }
bool wide_scene(int scene) { return scene >= 1 && scene <= 4; }
template <size_t N> void patch_bytes(addr at, const uint8_t (&from)[N], const uint8_t (&to)[N]) { patch(at, from, to); }

// Points a call instruction at a handler that replaces the callee for this one place.
void redirect_call(addr at, addr callee, const char* name, Handler handler, uint32_t arg_bytes) {
    std::array<uint8_t, 5> from{0xe8}, to{0xe8};
    const uint32_t old_rel = callee - (at + 5), new_rel = make_thunk(name, handler, arg_bytes) - (at + 5);
    std::memcpy(&from[1], &old_rel, 4);
    std::memcpy(&to[1], &new_rel, 4);
    patch(at, from, to);
}
class MenuLock {
public:
    explicit MenuLock(addr menu) : locked_(ref<sim::Lock>(ref<addr>(menu + kMenuLock))) {}
private:
    sim::Locked locked_;
};

// ---- switching between wide and fixed screens --------------------------------------------------------------------
void move_window(addr window, int left) {
    for (const uint32_t field : {kWindowRect, kWindowContent}) {
        Rect& r = ref<Rect>(window + field);
        r = {left, r.top, left + r.right - r.left, r.bottom};
    }
}
addr new_picture(int width, int height) { // 16 bit
    const addr p = guest::call(0x54e221, {0x11c}); // operator new
    thiscall(0x537230, p, {uint32_t(width), uint32_t(height), 2});
    return p;
}
// Pictures for the space around a page; null when there are none or they do not cover it.
const std::vector<Backing>* page_art(addr game, int scene) {
    static std::map<std::string, std::vector<Backing>> loaded;
    if (!g_load_scene || scene < 5 || scene > 7) return nullptr;
    std::string name = scene == 5 ? "bg002" : "bg003";
    if (scene == 7) name = std::string("op_back.") + ptr<char>(ref<sim::List>(game + kGameCities).find(ref<int32_t>(game + kGameCity)) + 0x44);
    const auto [it, fresh] = loaded.try_emplace(name);
    if (fresh) {
        const std::vector<SceneArt> art = g_load_scene(name);
        const auto covers = [&](int x) { return std::ranges::any_of(art, [&](const SceneArt& a) { return a.x <= x && x < a.x + a.width && a.y <= 0 && a.y + a.height >= kTopOfStatusBar; }); };
        bool complete = !art.empty();
        for (int x = -content_shift(); complete && x < g_width - layout::kSidebar - content_shift(); ++x) complete = covers(x);
        if (!complete) log::info(log::Cat::App, "no wide picture for {}", name);
        else for (const SceneArt& a : art) {
            const addr picture = new_picture(a.width, a.height);
            std::ranges::copy(a.pixels, ptr<uint16_t>(ref<addr>(picture + kPicturePixels)));
            it->second.push_back({picture, a.x, a.y});
        }
    }
    return it->second.empty() ? nullptr : &it->second;
}
void set_mode(addr game, int scene) {
    const Page page{page_art(game, scene), scene};
    const bool wide = wide_scene(scene) || page.art;
    const addr menu = ref<addr>(kMenu);
    const int width = wide ? g_width : 800;
    MenuLock lock(menu);
    // Limits for tooltips, menus and message boxes, and the size of a screenshot (0x405d01).
    ref<int32_t>(menu + kMenuWidth) = width;
    ref<int32_t>(kScreenWidth) = width;
    if (has_program()) {
        ref<int32_t>(0x405d02) = width;
        // Where the pointer shows an ingredient instead of the arrow in the pizza editor (0x4058d0). Native code asks extra_pizza_width().
        ref<int32_t>(0x4062fa) = 0x244 + (page.art ? dx() : 0);
        ref<int32_t>(0x4063cc) = ref<int32_t>(0x4063fa) = 0x253 + (page.art ? dx() : 0);
    }
    g_page = page;
    // The minimap is the only window that lives through all scenes.
    if (const addr map = thiscall(0x528040, menu, {ref<uint32_t>(game + kGameMinimap), 0})) move_window(map, 635 + width - 800);
    if (std::exchange(g_wide, wide) != wide) ref<uint32_t>(menu + kMenuRedraw) = 1;
}
// void flip(), 0x539860: the picture of the new scene is complete and is about to reach Host::present.
void flip(Call& c) {
    g_shown_wide = g_wide;
    c.r.eax = thiscall(g_flip, c.r.ecx);
}
// void scene_change(), 0x485bb0: rebuilds all windows when another scene was requested. Films inside it present frames.
void scene_change(Call& c) {
    const addr game = c.r.ecx;
    if (const int next = ref<int32_t>(game + kGameNextScene)) set_mode(game, next);
    c.r.eax = thiscall(g_scene_change, game);
}

// ---- background of the main window -------------------------------------------------------------------------------
void draw_part(addr image, addr context, const Rect& area, int x, int y, bool picture = false) {
    int32_t* clip = ptr<int32_t>(context + kContextClip);
    const std::array<int32_t, 4> saved{clip[0], clip[1], clip[2], clip[3]};
    const std::array<int32_t, 4> part{std::max(saved[0], area.left), std::min(saved[1], area.right), std::max(saved[2], area.top), std::min(saved[3], area.bottom)};
    if (part[0] >= part[1] || part[2] >= part[3]) return;
    std::ranges::copy(part, clip);
    if (picture) thiscall(kPictureDraw, image, {context, uint32_t(x), uint32_t(y), uint32_t(-1), uint32_t(-1), 0, 0});
    else thiscall(kSpriteDraw, image, {context, uint32_t(x), uint32_t(y)});
    std::ranges::copy(saved, clip);
}
// Colours of an 8-bit sprite from row `top` down; key pixels keep the key's colour. Empty for other formats.
layout::Picture sprite_picture(addr s, int top) {
    if (!ref<uint8_t>(s + 0x39)) thiscall(0x53cea0, s); // loaded on demand
    const int width = ref<int16_t>(s + 6), height = ref<int16_t>(s + 8);
    layout::Picture art{width, height - top, {}};
    const uint8_t flags = ref<uint8_t>(s + 4), bits = ref<uint8_t>(s + 5);
    const std::span<const uint8_t> data(ptr<uint8_t>(ref<addr>(s + 0x2c)), ref<uint32_t>(s + 0x18));
    const size_t size = size_t(width) * size_t(height);
    if (bits != 8 || flags & 0x10 || height <= top) return art;
    const std::vector<uint8_t> indices = flags & 1 ? layout::unpack_runs(data, ref<uint8_t>(s + 0x1c), size) : std::vector<uint8_t>(data.begin(), data.end());
    if (indices.size() < size) return art;
    const uint16_t* palette = ptr<uint16_t>(ref<addr>(s + 0x28));
    art.pixels.reserve(size - size_t(top) * size_t(width));
    for (size_t i = size_t(top) * size_t(width); i < size; ++i) art.pixels.push_back(palette[indices[i]]);
    return art;
}
layout::Picture picture_rows(addr p, int top) {
    const int width = ref<int32_t>(p + kPictureWidth), height = ref<int32_t>(p + kPictureHeight);
    layout::Picture art{width, height - top, {}};
    if (height <= top) return art;
    const size_t first = size_t(top) * size_t(width), last = size_t(height) * size_t(width);
    const addr pixels = ref<addr>(p + kPicturePixels), palette = ref<addr>(p + kPicturePalette);
    if (ref<uint8_t>(p + kPictureBits) == 16) art.pixels.assign(ptr<uint16_t>(pixels) + first, ptr<uint16_t>(pixels) + last);
    else if (palette) for (size_t i = first; i < last; ++i) art.pixels.push_back(ptr<uint16_t>(palette + 4)[ptr<uint8_t>(pixels)[i]]);
    return art;
}
// A bar of the interface that has to be longer than its picture.
struct Bar {
    addr sprite = 0;                     // in the open main window; 0 when it has none
    bool picture = false;                // it is a picture object, not a sprite
    std::vector<layout::Piece> pieces;   // the picture is always the same
    // The columns between first and last hold plain texture that can be repeated.
    void prepare(addr s, int top, int first, int last) {
        sprite = s;
        if (!pieces.empty()) return;
        layout::Picture art = picture ? picture_rows(s, top) : sprite_picture(s, top);
        if (art.pixels.empty()) {
            log::warn(log::Cat::Compat, "unexpected picture format, the bar is not matched to its texture");
            art.pixels.assign(size_t(art.width) * size_t(art.height), 0);
        }
        pieces = layout::stretch(art, first, last, dx());
    }
    void draw(addr context, int x, int y, int top, int bottom) const {
        for (const layout::Piece& p : pieces) draw_part(sprite, context, {x + p.left, top, x + p.right, bottom}, x + p.shift, y, picture);
    }
};
Bar g_status_bar, g_zoom_bar, g_editor_bar{0, true, {}}, g_statistics_bar{0, true, {}};
Bar& page_bar() { return g_page.scene == 5 ? g_editor_bar : g_page.scene == 6 ? g_statistics_bar : g_status_bar; }
void page_background(addr context) {
    const int right = g_width - layout::kSidebar;
    for (const Backing& b : *g_page.art) draw_part(b.picture, context, {0, 0, right, kTopOfStatusBar}, content_shift() + b.x, b.y, true);
    const Bar& bar = page_bar();
    draw_part(g_page.background, context, {right, 0, g_width, kTopOfStatusBar}, dx(), 0, bar.picture);
    // Pizza editor and statistics hide the arch's gadget because their picture contains it.
    if (g_page.arch) draw_part(g_page.arch, context, {0, 0, right, kTopOfStatusBar}, 0x216 + dx(), -2);
    bar.draw(context, 0, 0, kTopOfStatusBar, 600);
}
constexpr int kPaper = 577;              // the statistics' backgrounds show the paper left of this column, the panel right of it
} // namespace

void draw_window_picture(addr picture, addr surface, int x, int y) {
    if (g_page.art && picture == g_page.background) page_background(surface);
    else thiscall(kPictureDraw, picture, {surface, uint32_t(x), uint32_t(y), kWholePicture, kWholePicture, 0, 0});
}
void draw_window_skin(addr sprite, addr surface, int x, int y) {
    if (g_page.art && sprite == g_page.background) { page_background(surface); return; }
    if (g_page.art && x == 0 && y == 0 && ref<int16_t>(sprite + 6) / (ref<uint8_t>(sprite + 5) / 8) == 800) {
        draw_part(sprite, surface, {0, 0, content_shift() + kPaper, 600}, content_shift(), 0);
        draw_part(sprite, surface, {dx() + kPaper, 0, g_width, 600}, dx(), 0);
        return;
    }
    if (!g_wide || sprite != g_status_bar.sprite) { thiscall(kSpriteDraw, sprite, {surface, uint32_t(x), uint32_t(y)}); return; }
    draw_part(sprite, surface, {g_width - layout::kSidebar, 0, g_width, kTopOfStatusBar}, x + dx(), y);
    g_status_bar.draw(surface, x, y, kTopOfStatusBar, 600);
}
void draw_element_picture(addr sprite, addr surface, int x, int y) {
    if (g_page.art && sprite == g_page.city) return;
    if (!g_wide || g_page.art || sprite != g_zoom_bar.sprite) thiscall(kSpriteDraw, sprite, {surface, uint32_t(x), uint32_t(y)});
    else g_zoom_bar.draw(surface, x, y, 0, 600);
}

namespace {
// ---- windows and gadgets -----------------------------------------------------------------------------------------
// void open_view(window*), 0x4859c0: adds the map gadget to the finished main window of scenes 1 to 4.
void open_view(Call& c) {
    const addr window = c.args[0];
    g_zoom_bar.sprite = 0;
    if (g_wide) {
        ref<Rect>(window + kWindowRect).right = ref<Rect>(window + kWindowContent).right = g_width;
        const addr entries = ref<addr>(window + kWindowGadgets);
        for (int i = 0, n = ref<int32_t>(window + kWindowGadgetCount); i < n; ++i) {
            const addr gadget = ref<addr>(entries + uint32_t(i) * 8);
            if (!gadget) continue;
            Rect& r = ref<Rect>(gadget + kGadgetRect);
            const uint32_t id = ref<uint32_t>(gadget + kGadgetId);
            int shift = r.left >= 534 && r.top < kTopOfStatusBar ? dx() : 0;
            // The bar below the map at the last zoom level grows, its text stays in the middle. The numbers are used
            // for other gadgets in the restaurant.
            if (id == kZoomBar && r.left == 0) { g_zoom_bar.prepare(ref<addr>(gadget + kGadgetSprite), 0, 45, 540); r.right += dx(); }
            else if (id == kZoomBarText && r.left < 534) shift = dx() / 2;
            r.left += shift; r.right += shift;
            ref<int32_t>(gadget + kGadgetX) += shift;
        }
        g_status_bar.prepare(ref<addr>(window + kWindowSkin), kTopOfStatusBar, 300, 585);
        ref<uint32_t>(window + kWindowRedraw) = 1;
    }
    c.r.eax = thiscall(g_open_view, c.r.ecx, {window});
}
// A window that covers the screen on a page: the main window comes first, the statistics put one more on it.
void open_page(addr menu, uint32_t id) {
    const addr window = thiscall(0x528040, menu, {id, 0});
    if (!window) return;
    ref<Rect>(window + kWindowRect).right = ref<Rect>(window + kWindowContent).right = g_width;
    ref<uint32_t>(window + kWindowRedraw) = 1;
    if (g_page.window) return;
    g_page.window = window;
    g_page.background = ref<addr>(window + (page_bar().picture ? kWindowPicture : kWindowSkin));
    page_bar().prepare(g_page.background, kTopOfStatusBar, 300, 585);
}
// int create_window(x, y, skin name, callback), 0x523bb0. The sidebar panels, tabs and the town list belong to the right
// edge, question boxes to the middle. The introduction of the campaign is cut to fit the arch beside it.
void create_window(Call& c) {
    const bool introduction = c.args[2] && !std::strcmp(ptr<char>(c.args[2]), "RQ_MISSION.spr"); // native windows bring the name in memory of their own
    constexpr int kMenuBox = 85;                 // 426 wide, in the middle of a menu's part left of its column (mirror::Player::Menu)
    int32_t x = int32_t(c.args[0]);
    const bool page = g_page.art && x == 0 && c.args[1] == 0 && !introduction;
    if (g_wide) x += x >= 0x231 || introduction ? dx() : x == 0xbb ? dx() / 2 : 0;
    else if (g_load_scene && x == 0xbb) x = kMenuBox;
    c.r.eax = thiscall(g_create_window, c.r.ecx, {uint32_t(x), c.args[1], c.args[2], c.args[3]});
    if (page) open_page(c.r.ecx, c.r.eax);
}
// int create_window(picture name, callback), 0x523c90
void create_picture_window(Call& c) {
    const addr menu = c.r.ecx;
    c.r.eax = thiscall(g_create_picture_window, menu, {c.args[0], c.args[1]});
    if (g_page.art) open_page(menu, c.r.eax);
}

// void show_loading(int grey), 0x406910: closes the page and shows the loading box on a copy of it, made grey in guest
// memory. Without the last step the copy can be shown like the page itself, with its column at the edge of the window.
void show_loading(Call& c) {
    const addr menu = ref<addr>(kMenu);
    if (!g_wide && c.args[0]) {
        const addr copy = new_picture(800, 600);
        thiscall(0x523de0, menu, {copy}); // take the screen
        thiscall(0x523900, menu, {copy}); // background behind all windows
    }
    c.r.eax = guest::call(g_show_loading, {g_wide ? c.args[0] : 0});
}

// ---- content of the pages ----------------------------------------------------------------------------------------
// The game keeps its own positions: they are moved when a gadget enters a window as wide as the screen, and moved back
// when the game asks for them.
bool page_window(addr window) {
    const Rect& r = ref<Rect>(window + kWindowRect);
    return g_page.art && r.left == 0 && r.top == 0 && r.right == g_width && r.bottom == 600;
}
// First column of gadgets that belong to the sidebar: the clock of the pizza editor hangs on its arch, the statistics
// put the button for help beside the tabs.
int page_edge(addr window) { return window == g_page.window ? 525 : 565; }
int page_shift(addr window, int x, int y) {
    if (window == g_page.window && y >= kTopOfStatusBar) return 0;
    return x >= page_edge(window) ? dx() : content_shift();
}
int page_unshift(addr window, int x, int y) {
    if (window == g_page.window && y >= kTopOfStatusBar) return 0;
    return x >= page_edge(window) + dx() ? dx() : content_shift();
}
void add_gadget(Call& c) { // void add(gadget*, int id), 0x530f80: every kind of gadget passes here
    const addr window = c.r.ecx, gadget = c.args[0];
    if (gadget && page_window(window)) {
        Rect& r = ref<Rect>(gadget + kGadgetRect);
        int32_t& x = ref<int32_t>(gadget + kGadgetX);
        if (window == g_page.window && c.args[1] == 0x1f4c && x == 0x216) g_page.arch = ref<addr>(gadget + kGadgetSprite);
        if (g_page.scene == 7 && window == g_page.window && c.args[1] == 0x1f4c) {
            g_page.city = ref<addr>(gadget + kGadgetSprite);
            r.left = 0; r.right = g_width - layout::kSidebar;
        } else {
            const bool ingredient = g_page.scene == 5 && int32_t(c.args[1]) >= 100000; // may reach below the arch
            const int shift = ingredient ? content_shift() : page_shift(window, x, ref<int32_t>(gadget + kGadgetY));
            r.left += shift; r.right += shift; x += shift;
        }
    }
    c.r.eax = thiscall(g_add_gadget, window, {gadget, c.args[1]});
}
void gadget_position(Call& c) { // int position(int id, int* x, int* y), 0x5314a0
    c.r.eax = thiscall(g_gadget_position, c.r.ecx, {c.args[0], c.args[1], c.args[2]});
    if (int32_t& x = ref<int32_t>(c.args[1]); c.r.eax && page_window(c.r.ecx)) x -= page_unshift(c.r.ecx, x, ref<int32_t>(c.args[2]));
}
void gadget_rect(Call& c) { // int rect(int id, RECT*), 0x5314f0
    c.r.eax = thiscall(g_gadget_rect, c.r.ecx, {c.args[0], c.args[1]});
    if (!c.r.eax || !page_window(c.r.ecx)) return;
    Rect& r = ref<Rect>(c.args[1]);
    const int shift = page_unshift(c.r.ecx, r.left, r.top);
    r.left -= shift; r.right -= shift;
}
void move_gadget(Call& c) { // int move(int id, int x, int y), 0x531400
    int x = int32_t(c.args[1]);
    const addr from = guest::caller_address(); // a canvas (0x5211a0) hands its own position, already moved, to its frame
    if (page_window(c.r.ecx) && !(from >= 0x5211a0 && from < 0x521260)) x += page_shift(c.r.ecx, x, int32_t(c.args[2]));
    c.r.eax = thiscall(g_move_gadget, c.r.ecx, {c.args[0], uint32_t(x), c.args[2]});
}
// Recipes store the places of their ingredients on the 800x600 screen. The pointer is on the wide one.
uint32_t pizza_column(uint32_t x) { return x - uint32_t(g_page.art && g_page.scene == 5 ? content_shift() : 0); }
void fits_dough(Call& c) { c.r.eax = thiscall(g_fits_dough, c.r.ecx, {pizza_column(c.args[0]), c.args[1], c.args[2]}); } // 0x53d720 (x, y, mask)
void drop_new(Call& c) { c.r.eax = guest::call(g_drop_new, {pizza_column(c.args[0]), c.args[1]}); }                      // 0x49da50 (x, y)
void drop_editor(Call& c) { c.r.eax = guest::call(g_drop_editor, {pizza_column(c.args[0]), c.args[1]}); }                // 0x499d20 (x, y)

// ---- zoom --------------------------------------------------------------------------------------------------------
void set_zoom(Call& c) { // void set_zoom(int), 0x485a80
    c.r.eax = thiscall(g_set_zoom, c.r.ecx, {uint32_t(std::min(int32_t(c.args[0]), layout::max_zoom(g_width)))});
}
void max_zoom(Call& c) { // int max_zoom(), 0x485ac0: decides whether the button is shown
    c.r.eax = uint32_t(std::min(int32_t(thiscall(g_max_zoom, c.r.ecx)), layout::max_zoom(g_width)));
}

// ---- the map grid ------------------------------------------------------------------------------------------------
// Cells are 12 bytes: x, y, contents. Position of cell (column, row) = origin + ((column - row) * w/2, (column + row) * h/2).
struct Grid {
    addr map, cells;
    int columns, rows;
    layout::Lattice lattice;
    explicit Grid(addr m) : map(m), cells(ref<addr>(m + 0x4c)), columns(ref<int32_t>(m + 0x1c)), rows(ref<int32_t>(m + 0x20)),
        lattice{ref<int32_t>(cells), ref<int32_t>(cells + 4), ref<int32_t>(m + 0xc), ref<int32_t>(m + 0x10)} {}
    bool contains(int column, int row) const { return column >= 0 && row >= 0 && column < columns && row < rows; }
    addr contents(int column, int row) const { return contains(column, row) ? ref<addr>(cells + uint32_t(row * columns + column) * 12 + 8) : 0; }
    // Original search for the cell under a point; false when there is none.
    bool find(int x, int y, bool on_screen, int& column, int& row) const {
        const layout::Cell near = lattice.at(on_screen ? x + ref<int32_t>(map + 0x24) : x, on_screen ? y + ref<int32_t>(map + 0x28) : y);
        if (!contains(near.column, near.row)) return false; // the search wraps around at the edges
        const addr cell = thiscall(0x4ed5a0, map, {uint32_t(x), uint32_t(y), !on_screen, 0});
        const uint32_t index = (cell - cells) / 12;
        if (cell < cells || index >= uint32_t(columns * rows)) return false;
        column = int(index % uint32_t(columns)); row = int(index / uint32_t(columns));
        return true;
    }
};
// void corner(const RECT*, int* column, int* row), 0x4eda60 upper left and 0x4edaf0 upper right: the range of cells to
// draw. The originals read the contents of the cell found, which only exist close to the buildings and rooms.
template <bool Right> void corner(Call& c) {
    const Grid grid(c.r.ecx);
    const Rect& r = ref<Rect>(c.args[0]);
    const int x = Right ? r.right : r.left;
    int column, row;
    if (!grid.find(x, r.top, false, column, row)) {
        const layout::Cell cell = grid.lattice.at(x + (Right ? 8 : -2) * grid.lattice.width / 2, r.top - grid.lattice.height);
        column = cell.column; row = cell.row; // may be outside; every reader checks
    }
    ref<int32_t>(c.args[1]) = column;
    ref<int32_t>(c.args[2]) = row;
}
// int can_place(x, y, commit, is_cell, screen x, screen y), 0x489180. Furniture covers up to two cells around the
// pointer, and the original reads their contents without a check.
void can_place(Call& c) {
    const addr game = c.r.ecx, map = ref<addr>(game + kGameMap);
    if (ref<int32_t>(game + 0x344) != -1) {
        bool possible = map != 0;
        if (possible) {
            const Grid grid(map);
            int column = int32_t(c.args[0]), row = int32_t(c.args[1]);
            possible = c.args[3] || grid.find(column, row, true, column, row);
            for (int i = 0; possible && i < 25; ++i) possible = grid.contents(column + i % 5 - 2, row + i / 5 - 2) != 0;
        }
        if (!possible) { ref<uint32_t>(game + 0x358) = 0; c.r.eax = 0; return; }
    }
    c.r.eax = thiscall(g_can_place, game, {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4], c.args[5]});
}

// ---- restaurant interior -----------------------------------------------------------------------------------------
int sprite_width(addr sprite) { return ref<int16_t>(sprite + 6) / (ref<uint8_t>(sprite + 5) / 8); }
bool interior(addr map) { return ref<int32_t>(map + 0xc) == 0x10 && ref<addr>(map + 0x74); }
// void map_limits(), 0x4ed0a0: range of the camera for the current view size.
void map_limits(Call& c) {
    const addr map = c.r.ecx;
    int32_t &margin_right = ref<int32_t>(map + 0x10168), &margin_left = ref<int32_t>(map + 0x1016c);
    if (interior(map)) { margin_left = 0x41; margin_right = 0; } // 0x4eae00
    c.r.eax = thiscall(g_map_limits, map);
    if (!interior(map)) return;
    const int first = ref<int32_t>(map + 0x2c), last = ref<int32_t>(map + 0x34);
    const addr sprite = ref<addr>(map + 0x74);
    const int left = first - 16 * ref<int32_t>(kIsoColumns) + ref<int16_t>(sprite + 0xa), right = left + sprite_width(sprite);
    const layout::Range range = layout::room_camera(first + margin_left, last - margin_right, left, right, ref<int32_t>(kBaseViewWidth));
    margin_left = range.low - first;
    margin_right = last - range.high;
    for (const uint32_t camera : {0x24u, 0xe8u}) ref<int32_t>(map + camera) = std::clamp(ref<int32_t>(map + camera), range.low, range.high);
    // A room set up while the city shows its last zoom level starts 56 lines too high (0x4ed3e9) and shows stale lines.
    const int highest = ref<int32_t>(map + 0x30) - ref<int32_t>(map + 0x10174), lowest = ref<int32_t>(map + 0x38) + ref<int32_t>(map + 0x10170);
    for (const uint32_t camera : {0x28u, 0xecu}) ref<int32_t>(map + camera) = std::min(std::max(ref<int32_t>(map + camera), highest), lowest);
}
// The ground of a room, 0x4efc73. Outside its picture nothing else erases the previous frame. A plain black edge looks
// cut off, so the colours at the edge of the picture run out into the dark.
constexpr int kGlow = 160;
struct RoomEdges {
    addr data = 0;
    uint32_t size = 0;                 // an address can be used again for another room
    std::vector<uint16_t> left, right; // one colour per row
    std::array<uint8_t, kGlow> light{};
} g_edges; // timer thread
void prepare_edges(addr sprite) {
    if (g_edges.data && g_edges.data == ref<addr>(sprite + 0x2c) && g_edges.size == ref<uint32_t>(sprite + 0x18)) return;
    const layout::Picture art = sprite_picture(sprite, 0);
    g_edges.data = ref<addr>(sprite + 0x2c);
    g_edges.size = ref<uint32_t>(sprite + 0x18);
    g_edges.left = layout::edge_colours(art, 0);
    g_edges.right = layout::edge_colours(art, art.width - layout::kEdgeColumns);
    for (int d = 0; d < kGlow; ++d) {
        const float f = 1 - float(d) / kGlow;
        g_edges.light[size_t(d)] = uint8_t(std::max(4.f, 136 * f * f * (3 - 2 * f))); // dithering takes up to 3 off and wraps around below 0
    }
}
void draw_room_edges(addr sprite, addr context, int x, int y) {
    prepare_edges(sprite);
    const int left = x + ref<int16_t>(sprite + 0xa), right = left + sprite_width(sprite), top = y + ref<int16_t>(sprite + 0xc);
    const int32_t* clip = ptr<int32_t>(context + kContextClip);
    const uint32_t pitch = ref<uint32_t>(context + kContextPitch);
    const auto put = [](uint8_t* pixel, uint16_t colour, uint8_t light) { std::memcpy(pixel, &colour, 2); pixel[2] = light; };
    for (int y = clip[2]; y < clip[3]; ++y) {
        uint8_t* line = ptr<uint8_t>(ref<addr>(context + kContextPixels)) + size_t(y) * pitch; // colour 2, light 1
        const auto colour = [&](const std::vector<uint16_t>& edge) { return edge.empty() ? uint16_t(0) : edge[size_t(std::clamp(y - top, 0, int(edge.size()) - 1))]; };
        if (const int end = std::min(left, clip[1]); end > clip[0]) {
            const int dark = std::clamp(left - kGlow, clip[0], end);
            std::memset(line + clip[0] * 3, 0, size_t(dark - clip[0]) * 3);
            for (int x = dark; x < end; ++x) put(line + x * 3, colour(g_edges.left), g_edges.light[size_t(left - 1 - x)]);
        }
        if (const int from = std::max(right, clip[0]); from < clip[1]) {
            const int dark = std::clamp(right + kGlow, from, clip[1]);
            for (int x = from; x < dark; ++x) put(line + x * 3, colour(g_edges.right), g_edges.light[size_t(x - right)]);
            std::memset(line + dark * 3, 0, size_t(clip[1] - dark) * 3);
        }
    }
}
} // namespace

int logical_width(const Settings& s, int window_w, int window_h) {
    return s.aspect == Aspect::Wide ? layout::logical_width(window_w, window_h) : 800;
}
void draw_room_ground(addr sprite, addr surface, addr changed_area, int x, int y, uint32_t light) {
    if (g_width > 800) draw_room_edges(sprite, surface, x, y);
    thiscall(kIsoSpriteDraw, sprite, {surface, changed_area, uint32_t(x), uint32_t(y), light});
}
void draw_building_site(addr picture, addr surface, int y) {
    constexpr addr kClear = 0x539550;
    constexpr uint32_t kWhole = uint32_t(-9999);            // as width and height
    int x = 0;
    if (g_width > 800) {
        thiscall(kClear, surface);
        x = (ref<uint16_t>(surface + kContextWidth) - ref<int32_t>(picture + kPictureWidth)) / 2;
    }
    thiscall(kPictureDraw, picture, {surface, uint32_t(x), uint32_t(y), kWhole, kWhole, 0, 0});
}
int extra_pizza_width() { return g_page.art ? dx() : 0; }
View current_view() {
    return g_shown_wide ? View{0, g_width, true} : View{};
}
void install_widescreen(int width, SceneLoader load_scene) {
    if (width <= 800) return;
    g_width = std::min(width, layout::kMaxWidth) & ~1;
    ref<int32_t>(kViewWidth) = ref<int32_t>(kBaseViewWidth) = g_width - 204;
    g_flip = hook(0x539860, "flip", flip, 0, 5);
    g_scene_change = hook(0x485bb0, "scene change", scene_change, 0, 5);
    g_open_view = hook(0x4859c0, "open view", open_view, 4, 7);
    g_create_window = hook(0x523bb0, "create window", create_window, 16, 7);
    g_set_zoom = hook(0x485a80, "set zoom", set_zoom, 4, 5);
    g_max_zoom = hook(0x485ac0, "max zoom", max_zoom, 0, 7);
    g_map_limits = hook(0x4ed0a0, "map limits", map_limits, 0, 6);
    g_can_place = hook(0x489180, "can place", can_place, 24, 5);
    hook(0x4eda60, "left corner", corner<false>, 12, 5);
    hook(0x4edaf0, "right corner", corner<true>, 12, 5);
    // The places where original code draws the pictures that native code draws through the functions above.
    redirect_call(0x52f400, kSpriteDraw, "window skin", [](Call& c) { draw_window_skin(c.r.ecx, c.args[0], int(c.args[1]), int(c.args[2])); }, 12);
    redirect_call(0x52b3e5, kSpriteDraw, "gadget picture", [](Call& c) { draw_element_picture(c.r.ecx, c.args[0], int(c.args[1]), int(c.args[2])); }, 12);
    redirect_call(0x4efc73, kIsoSpriteDraw, "room ground", [](Call& c) { draw_room_ground(c.r.ecx, c.args[0], c.args[1], int(c.args[2]), int(c.args[3]), c.args[4]); }, 20);
    redirect_call(0x4851f9, kPictureDraw, "building site", [](Call& c) { draw_building_site(c.r.ecx, c.args[0], int(c.args[2])); }, 28);
    if (load_scene) {
        const uint8_t minimap[] = {0x81, 0x3b, 0x44, 0x02, 0, 0}, arrow[] = {0x3d, 0x53, 0x02, 0, 0}; // rewritten by set_mode
        patch_bytes(0x4062f8, minimap, minimap);
        patch_bytes(0x4063cb, arrow, arrow);
        patch_bytes(0x4063f9, arrow, arrow);
        g_load_scene = std::move(load_scene);
        g_create_picture_window = hook(0x523c90, "create picture window", create_picture_window, 8, 7);
        g_add_gadget = hook(0x530f80, "add gadget", add_gadget, 8, 5);
        g_gadget_position = hook(0x5314a0, "gadget position", gadget_position, 12, 5);
        g_gadget_rect = hook(0x5314f0, "gadget rect", gadget_rect, 8, 5);
        g_move_gadget = hook(0x531400, "move gadget", move_gadget, 12, 9);
        g_fits_dough = hook(0x53d720, "fits dough", fits_dough, 12, 6);
        g_drop_new = hook(0x49da50, "drop ingredient", drop_new, 0, 6);
        g_drop_editor = hook(0x499d20, "drop ingredient", drop_editor, 0, 6);
        g_show_loading = hook(0x406910, "show loading", show_loading, 0, 7);
        redirect_call(0x52f422, kPictureDraw, "window picture", [](Call& c) { draw_window_picture(c.r.ecx, c.args[0], int(c.args[1]), int(c.args[2])); }, 28);
    }
    log::info(log::Cat::App, "wide view: {}x600", g_width);
}
} // namespace pc2::game
