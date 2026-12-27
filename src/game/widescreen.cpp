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
#include "sim/city.h"
#include "sim/gui_picture.h"
#include "sim/gui_window.h"
#include "sim/map.h"
#include "sim/palette.h"
#include "sim/picture.h"
#include "sim/sprite.h"
#include "sim/surface.h"

namespace pc2::game {
using namespace guest;
namespace {
using sim::Rect;
using sim::Game;
using sim::Surface;
using sim::gui::Element;
using sim::gui::Window;

constexpr int32_t kZoomBar = 8014, kZoomBarText = 8015, kArch = 8012;    // elements of the main window
constexpr int kNarrow = 800, kHeight = 600;      // the original screen
constexpr int kTopOfStatusBar = 551;
constexpr uint32_t kWholePicture = uint32_t(sim::Picture::kAll);     // as width and height

int g_width = kNarrow;                       // logical width of the wide screens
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
addr g_create_picture_window, g_add_element, g_element_position, g_element_rect, g_move_element, g_fits_dough, g_drop_new, g_drop_editor, g_show_loading;

int dx() { return g_width - kNarrow; }
int content_shift() { return dx() / 2; }
bool wide_scene(int scene) { return scene >= Game::CityView && scene <= Game::RestaurantView; }

// ---- switching between wide and fixed screens --------------------------------------------------------------------
void move_window(addr window, int left) {
    Window& w = ref<Window>(window);
    for (Rect* const r : {&w.area, &w.inside}) *r = {left, r->top, left + r->right - r->left, r->bottom};
}
addr new_picture(int width, int height) {
    constexpr uint32_t kBytesPerPixel = 2;
    const addr p = guest::call(function::kAllocate, {sim::Picture::kBytes});
    thiscall(function::kCreatePicture, p, {uint32_t(width), uint32_t(height), kBytesPerPixel});
    return p;
}
// Pictures for the space around a page; null when there are none or they do not cover it.
const std::vector<Backing>* page_art(addr game, int scene) {
    static std::map<std::string, std::vector<Backing>> loaded;
    if (!g_load_scene || scene < Game::PizzaView || scene > Game::SystemView) return nullptr;
    std::string name = scene == Game::PizzaView ? "bg002" : "bg003";
    if (scene == Game::SystemView) name = std::string("op_back.") + ref<Game>(game).played_city().file().short_name;
    const auto [it, fresh] = loaded.try_emplace(name);
    if (fresh) {
        const std::vector<SceneArt> art = g_load_scene(name);
        const auto covers = [&](int x) {
            return std::ranges::any_of(art, [&](const SceneArt& a) { return a.x <= x && x < a.x + a.width && a.y <= 0 && a.y + a.height >= kTopOfStatusBar; });
        };
        bool complete = !art.empty();
        for (int x = -content_shift(); complete && x < g_width - layout::kSidebar - content_shift(); ++x) complete = covers(x);
        if (!complete) log::info(log::Cat::App, "no wide picture for {}", name);
        else for (const SceneArt& a : art) {
            const addr picture = new_picture(a.width, a.height);
            std::ranges::copy(a.pixels, reinterpret_cast<uint16_t*>(ref<sim::Picture>(picture).data().get()));
            it->second.push_back({picture, a.x, a.y});
        }
    }
    return it->second.empty() ? nullptr : &it->second;
}
void set_mode(addr game, int scene) {
    const Page page{page_art(game, scene), scene};
    const bool wide = wide_scene(scene) || page.art;
    sim::gui::MenuSystem& menu = *menu_system();
    const int width = wide ? g_width : kNarrow;
    const sim::Locked locked(*menu.lock);
    // Limits for tooltips, menus and message boxes, and the size of a screenshot (0x405d01).
    menu.width = width;
    ref<int32_t>(kScreenWidth) = width;
    g_page = page;
    constexpr int kMinimapX = 635;               // the only window that lives through all scenes
    if (const addr map = thiscall(function::kFindWindow, to_guest(&menu), {uint32_t(ref<Game>(game).small_map_number()), 0}))
        move_window(map, kMinimapX + width - kNarrow);
    if (std::exchange(g_wide, wide) != wide) menu.changed_all = 1;
}
// void flip(), 0x539860: the picture of the new scene is complete and is about to reach Host::present.
void flip(Call& c) {
    g_shown_wide = g_wide;
    c.r.eax = thiscall(g_flip, c.r.ecx);
}
// void scene_change(), 0x485bb0: rebuilds all windows when another scene was requested. Films inside it present frames.
void scene_change(Call& c) {
    const addr game = c.r.ecx;
    if (const int next = ref<Game>(game).next_view()) set_mode(game, next);
    c.r.eax = thiscall(g_scene_change, game);
}

// ---- background of the main window -------------------------------------------------------------------------------
void draw_part(addr image, addr context, const Rect& area, int x, int y, bool picture = false) {
    Surface& surface = ref<Surface>(context);
    const auto set_clip = [&](const Rect& r) {
        surface.clip_left() = r.left; surface.clip_right() = r.right; surface.clip_top() = r.top; surface.clip_bottom() = r.bottom;
    };
    const Rect saved = surface.clip();
    const Rect part{std::max(saved.left, area.left), std::max(saved.top, area.top), std::min(saved.right, area.right), std::min(saved.bottom, area.bottom)};
    if (part.left >= part.right || part.top >= part.bottom) return;
    set_clip(part);
    if (picture) thiscall(function::kDrawPicture, image, {context, uint32_t(x), uint32_t(y), uint32_t(-1), uint32_t(-1), 0, 0});
    else thiscall(function::kDrawSprite, image, {context, uint32_t(x), uint32_t(y)});
    set_clip(saved);
}
int sprite_width(addr sprite) { return ref<sim::Sprite>(sprite).row_width(); }
addr sprite_of(const Element* e) { return to_guest(static_cast<const sim::gui::PictureElement*>(e)->picture.sprite.get()); }
// Colours of an 8-bit sprite from row `top` down; key pixels keep the key's colour. Empty for other formats.
layout::Picture sprite_picture(addr address, int top) {
    using sim::Sprite;
    Sprite& s = ref<Sprite>(address);
    if (!s.loaded()) thiscall(function::kLoadSprite, address);
    const int width = s.row_bytes(), height = s.rows();
    layout::Picture art{width, height - top, {}};
    const std::span<const uint8_t> data(s.data().get(), uint32_t(s.data_bytes()));
    const size_t size = size_t(width) * size_t(height);
    if (s.bits_per_pixel() != 8 || s.flags() & Sprite::kCoverage || height <= top) return art;
    const std::vector<uint8_t> indices = s.flags() & Sprite::kRuns ? layout::unpack_runs(data, uint8_t(s.key()), size)
        : std::vector<uint8_t>(data.begin(), data.end());
    if (indices.size() < size) return art;
    const uint16_t* palette = s.colours().get();
    art.pixels.reserve(size - size_t(top) * size_t(width));
    for (size_t i = size_t(top) * size_t(width); i < size; ++i) art.pixels.push_back(palette[indices[i]]);
    return art;
}
layout::Picture picture_rows(addr address, int top) {
    sim::Picture& p = ref<sim::Picture>(address);
    const int width = p.width(), height = p.height();
    layout::Picture art{width, height - top, {}};
    if (height <= top) return art;
    const size_t first = size_t(top) * size_t(width), last = size_t(height) * size_t(width);
    const uint8_t* const pixels = p.data().get();
    if (p.bits_per_pixel() == 16) art.pixels.assign(reinterpret_cast<const uint16_t*>(pixels) + first, reinterpret_cast<const uint16_t*>(pixels) + last);
    else if (p.palette()) for (size_t i = first; i < last; ++i) art.pixels.push_back(p.palette()->colours[pixels[i]]);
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
Bar& page_bar() { return g_page.scene == Game::PizzaView ? g_editor_bar : g_page.scene == Game::StatisticsView ? g_statistics_bar : g_status_bar; }
constexpr int kArchX = 534, kPlainFrom = 300, kPlainUntil = 585;   // on the narrow screen; between the last two the status bar is plain
void page_background(addr context) {
    const int right = g_width - layout::kSidebar;
    for (const Backing& b : *g_page.art) draw_part(b.picture, context, {0, 0, right, kTopOfStatusBar}, content_shift() + b.x, b.y, true);
    const Bar& bar = page_bar();
    draw_part(g_page.background, context, {right, 0, g_width, kTopOfStatusBar}, dx(), 0, bar.picture);
    // Pizza editor and statistics hide the arch's element because their picture contains it.
    if (g_page.arch) draw_part(g_page.arch, context, {0, 0, right, kTopOfStatusBar}, kArchX + dx(), -2);
    bar.draw(context, 0, 0, kTopOfStatusBar, kHeight);
}
constexpr int kPaper = 577;              // the statistics' backgrounds show the paper left of this column, the panel right of it
} // namespace

void draw_window_picture(addr picture, addr surface, int x, int y) {
    if (g_page.art && picture == g_page.background) page_background(surface);
    else thiscall(function::kDrawPicture, picture, {surface, uint32_t(x), uint32_t(y), kWholePicture, kWholePicture, 0, 0});
}
void draw_window_skin(addr sprite, addr surface, int x, int y) {
    if (g_page.art && sprite == g_page.background) { page_background(surface); return; }
    if (g_page.art && x == 0 && y == 0 && sprite_width(sprite) == kNarrow) {
        draw_part(sprite, surface, {0, 0, content_shift() + kPaper, kHeight}, content_shift(), 0);
        draw_part(sprite, surface, {dx() + kPaper, 0, g_width, kHeight}, dx(), 0);
        return;
    }
    if (!g_wide || sprite != g_status_bar.sprite) { thiscall(function::kDrawSprite, sprite, {surface, uint32_t(x), uint32_t(y)}); return; }
    draw_part(sprite, surface, {g_width - layout::kSidebar, 0, g_width, kTopOfStatusBar}, x + dx(), y);
    g_status_bar.draw(surface, x, y, kTopOfStatusBar, kHeight);
}
void draw_element_picture(addr sprite, addr surface, int x, int y) {
    if (g_page.art && sprite == g_page.city) return;
    if (!g_wide || g_page.art || sprite != g_zoom_bar.sprite) thiscall(function::kDrawSprite, sprite, {surface, uint32_t(x), uint32_t(y)});
    else g_zoom_bar.draw(surface, x, y, 0, kHeight);
}

namespace {
// ---- windows and elements -----------------------------------------------------------------------------------------
// void open_view(window*), 0x4859c0: adds the map element to the finished main window of scenes 1 to 4.
void open_view(Call& c) {
    const addr window = c.args[0];
    g_zoom_bar.sprite = 0;
    if (g_wide) {
        Window& w = ref<Window>(window);
        w.area.right = w.inside.right = g_width;
        for (int i = 0, n = w.count; i < n; ++i) {
            Element* const element = w.in_order[i].element.get();
            if (!element) continue;
            Rect& r = element->area;
            int shift = r.left >= kArchX && r.top < kTopOfStatusBar ? dx() : 0;
            // The bar below the map at the last zoom level grows, its text stays in the middle. The numbers are used
            // for other elements in the restaurant.
            if (element->id == kZoomBar && r.left == 0) { g_zoom_bar.prepare(sprite_of(element), 0, 45, 540); r.right += dx(); }
            else if (element->id == kZoomBarText && r.left < kArchX) shift = dx() / 2;
            r.left += shift; r.right += shift;
            element->x += shift;
        }
        g_status_bar.prepare(to_guest(w.background.sprite.get()), kTopOfStatusBar, kPlainFrom, kPlainUntil);
        w.changed_all = 1;
    }
    c.r.eax = thiscall(g_open_view, c.r.ecx, {window});
}
// A window that covers the screen on a page: the main window comes first, the statistics put one more on it.
void open_page(addr menu, uint32_t id) {
    const addr window = thiscall(function::kFindWindow, menu, {id, 0});
    if (!window) return;
    Window& w = ref<Window>(window);
    w.area.right = w.inside.right = g_width;
    w.changed_all = 1;
    if (g_page.window) return;
    g_page.window = window;
    g_page.background = page_bar().picture ? to_guest(w.image.get()) : to_guest(w.background.sprite.get());
    page_bar().prepare(g_page.background, kTopOfStatusBar, kPlainFrom, kPlainUntil);
}
// int create_window(x, y, skin name, callback), 0x523bb0. The sidebar panels, tabs and the town list belong to the right
// edge, question boxes to the middle. The introduction of the campaign is cut to fit the arch beside it.
void create_window(Call& c) {
    const bool introduction = c.args[2] && !std::strcmp(ptr<char>(c.args[2]), "RQ_MISSION.spr"); // native windows bring the name in memory of their own
    constexpr int kFirstOfSidebar = 561, kMiddle = 187;   // where the original puts a panel of the sidebar and a question
    constexpr int kMenuBox = 85;                 // 426 wide, in the middle of a menu's part left of its column (mirror::Player::Menu)
    int32_t x = int32_t(c.args[0]);
    const bool page = g_page.art && x == 0 && c.args[1] == 0 && !introduction;
    if (g_wide) x += x >= kFirstOfSidebar || introduction ? dx() : x == kMiddle ? dx() / 2 : 0;
    else if (g_load_scene && x == kMiddle) x = kMenuBox;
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
        const addr copy = new_picture(kNarrow, kHeight);
        thiscall(function::kTakeScreen, menu, {copy});
        thiscall(function::kSetBackground, menu, {copy});
    }
    c.r.eax = guest::call(g_show_loading, {g_wide ? c.args[0] : 0});
}

// ---- content of the pages ----------------------------------------------------------------------------------------
// The game keeps its own positions: they are moved when a element enters a window as wide as the screen, and moved back
// when the game asks for them.
bool page_window(addr window) {
    const Rect& r = ref<Window>(window).area;
    return g_page.art && r.left == 0 && r.top == 0 && r.right == g_width && r.bottom == kHeight;
}
// First column of elements that belong to the sidebar: the clock of the pizza editor hangs on its arch, the statistics
// put the button for help beside the tabs.
constexpr int32_t kFirstIngredient = 100000;  // the elements of the ingredients on a pizza
int page_edge(addr window) {
    constexpr int kOfPage = 525, kOfOthers = 565;
    return window == g_page.window ? kOfPage : kOfOthers;
}
int page_shift(addr window, int x, int y) {
    if (window == g_page.window && y >= kTopOfStatusBar) return 0;
    return x >= page_edge(window) ? dx() : content_shift();
}
int page_unshift(addr window, int x, int y) {
    if (window == g_page.window && y >= kTopOfStatusBar) return 0;
    return x >= page_edge(window) + dx() ? dx() : content_shift();
}
void add_element(Call& c) { // void add(element*, int id), 0x530f80: every kind of element passes here
    const addr window = c.r.ecx;
    Element* const element = ptr<Element>(c.args[0]);
    if (element && page_window(window)) {
        Rect& r = element->area;
        int32_t& x = element->x;
        const auto id = int32_t(c.args[1]);
        const bool is_picture = window == g_page.window && id == kArch;     // on the computer page this is the city
        if (is_picture && x == kArchX) g_page.arch = sprite_of(element);
        if (is_picture && g_page.scene == Game::SystemView) {
            g_page.city = sprite_of(element);
            r.left = 0; r.right = g_width - layout::kSidebar;
        } else {
            const bool ingredient = g_page.scene == Game::PizzaView && id >= kFirstIngredient; // may reach below the arch
            const int shift = ingredient ? content_shift() : page_shift(window, x, element->y);
            r.left += shift; r.right += shift; x += shift;
        }
    }
    c.r.eax = thiscall(g_add_element, window, {c.args[0], c.args[1]});
}
void element_position(Call& c) { // int position(int id, int* x, int* y), 0x5314a0
    c.r.eax = thiscall(g_element_position, c.r.ecx, {c.args[0], c.args[1], c.args[2]});
    if (int32_t& x = ref<int32_t>(c.args[1]); c.r.eax && page_window(c.r.ecx)) x -= page_unshift(c.r.ecx, x, ref<int32_t>(c.args[2]));
}
void element_rect(Call& c) { // int rect(int id, RECT*), 0x5314f0
    c.r.eax = thiscall(g_element_rect, c.r.ecx, {c.args[0], c.args[1]});
    if (!c.r.eax || !page_window(c.r.ecx)) return;
    Rect& r = ref<Rect>(c.args[1]);
    const int shift = page_unshift(c.r.ecx, r.left, r.top);
    r.left -= shift; r.right -= shift;
}
void move_element(Call& c) { // int move(int id, int x, int y), 0x531400
    int x = int32_t(c.args[1]);
    if (page_window(c.r.ecx)) x += page_shift(c.r.ecx, x, int32_t(c.args[2]));
    c.r.eax = thiscall(g_move_element, c.r.ecx, {c.args[0], uint32_t(x), c.args[2]});
}
// Recipes store the places of their ingredients on the 800x600 screen. The pointer is on the wide one.
uint32_t pizza_column(uint32_t x) { return x - uint32_t(g_page.art && g_page.scene == Game::PizzaView ? content_shift() : 0); }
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
// Position of cell (column, row) = origin + ((column - row) * w/2, (column + row) * h/2).
struct Grid {
    sim::Map& map;
    const sim::Cell* cells;
    int columns, rows;
    layout::Lattice lattice;
    explicit Grid(addr m) : map(ref<sim::Map>(m)), cells(map.cells().get()), columns(map.columns()), rows(map.rows()),
        lattice{cells->x, cells->y, map.cell_width(), map.cell_height()} {}
    bool contains(int column, int row) const { return column >= 0 && row >= 0 && column < columns && row < rows; }
    bool has_contents(int column, int row) const { return contains(column, row) && cells[row * columns + column].state; }
    // Original search for the cell under a point; false when there is none.
    bool find(int x, int y, bool on_screen, int& column, int& row) const {
        const layout::Cell near = lattice.at(on_screen ? x + map.view_x() : x, on_screen ? y + map.view_y() : y);
        if (!contains(near.column, near.row)) return false; // the search wraps around at the edges
        const auto* const cell = ptr<sim::Cell>(thiscall(function::kCellAt, to_guest(&map), {uint32_t(x), uint32_t(y), !on_screen, 0}));
        const auto index = uint32_t(cell - cells);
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
    constexpr int kSide = 5, kBefore = 2;       // of the square of cells
    const addr address = c.r.ecx;
    Game& game = ref<Game>(address);
    if (game.placed_type() != -1) {
        bool possible = bool(game.shown_map());
        if (possible) {
            const Grid grid(to_guest(game.shown_map().get()));
            int column = int32_t(c.args[0]), row = int32_t(c.args[1]);
            possible = c.args[3] || grid.find(column, row, true, column, row);
            for (int i = 0; possible && i < kSide * kSide; ++i) possible = grid.has_contents(column + i % kSide - kBefore, row + i / kSide - kBefore);
        }
        if (!possible) { game.can_be_placed() = 0; c.r.eax = 0; return; }
    }
    c.r.eax = thiscall(g_can_place, address, {c.args[0], c.args[1], c.args[2], c.args[3], c.args[4], c.args[5]});
}

// ---- restaurant interior -----------------------------------------------------------------------------------------
bool is_interior(sim::Map& map) { return map.is_room() && map.ground(); }
// void map_limits(), 0x4ed0a0: range of the camera for the current view size.
void map_limits(Call& c) {
    constexpr int kUsualMargin = 65;            // 0x4eae00
    sim::Map& map = ref<sim::Map>(c.r.ecx);
    int32_t &margin_right = map.view_margin_right(), &margin_left = map.view_margin_left();
    if (is_interior(map)) { margin_left = kUsualMargin; margin_right = 0; }
    c.r.eax = thiscall(g_map_limits, c.r.ecx);
    if (!is_interior(map)) return;
    const int first = map.view_min_x(), last = map.view_max_x();
    sim::Sprite& ground = *map.ground();
    const int left = first - sim::Map::kRoomCell * ref<int32_t>(kCellsAround) + ground.left(), right = left + ground.row_width();
    const layout::Range range = layout::room_camera(first + margin_left, last - margin_right, left, right, ref<int32_t>(kBaseViewWidth));
    margin_left = range.low - first;
    margin_right = last - range.high;
    for (int32_t* const x : {&map.view_x(), &map.wanted_view_x()}) *x = std::clamp(*x, range.low, range.high);
    // A room set up while the city shows its last zoom level starts 56 lines too high (0x4ed3e9) and shows stale lines.
    const int highest = map.view_min_y() - map.view_margin_top(), lowest = map.view_max_y() + map.view_margin_bottom();
    for (int32_t* const y : {&map.view_y(), &map.wanted_view_y()}) *y = std::min(std::max(*y, highest), lowest);
}
// The ground of a room, 0x4efc73. Outside its picture nothing else erases the previous frame. A plain black edge looks
// cut off, so the colours at the edge of the picture run out into the dark.
constexpr int kGlow = 160;
struct RoomEdges {
    const uint8_t* data = nullptr;
    int32_t size = 0;                  // an address can be used again for another room
    std::vector<uint16_t> left, right; // one colour per row
    std::array<uint8_t, kGlow> light{};
} g_edges; // timer thread
void prepare_edges(addr sprite) {
    sim::Sprite& s = ref<sim::Sprite>(sprite);
    if (g_edges.data && g_edges.data == s.data().get() && g_edges.size == s.data_bytes()) return;
    const layout::Picture art = sprite_picture(sprite, 0);
    g_edges.data = s.data().get();
    g_edges.size = s.data_bytes();
    g_edges.left = layout::edge_colours(art, 0);
    g_edges.right = layout::edge_colours(art, art.width - layout::kEdgeColumns);
    for (int d = 0; d < kGlow; ++d) {
        const float f = 1 - float(d) / kGlow;
        g_edges.light[size_t(d)] = uint8_t(std::max(4.f, 136 * f * f * (3 - 2 * f))); // dithering takes up to 3 off and wraps around below 0
    }
}
void draw_room_edges(addr sprite, addr context, int x, int y) {
    prepare_edges(sprite);
    sim::Sprite& ground = ref<sim::Sprite>(sprite);
    Surface& surface = ref<Surface>(context);
    const int left = x + ground.left(), right = left + ground.row_width(), top = y + ground.top();
    const Rect clip = surface.clip();
    const auto put = [](uint8_t* pixel, uint16_t colour, uint8_t light) { std::memcpy(pixel, &colour, 2); pixel[2] = light; };
    for (int y = clip.top; y < clip.bottom; ++y) {
        uint8_t* line = reinterpret_cast<uint8_t*>(surface.pixels().get()) + size_t(y) * uint32_t(surface.row()); // colour 2, light 1
        const auto colour = [&](const std::vector<uint16_t>& edge) {
            return edge.empty() ? uint16_t(0) : edge[size_t(std::clamp(y - top, 0, int(edge.size()) - 1))];
        };
        if (const int end = std::min(left, clip.right); end > clip.left) {
            const int dark = std::clamp(left - kGlow, clip.left, end);
            std::memset(line + clip.left * 3, 0, size_t(dark - clip.left) * 3);
            for (int x = dark; x < end; ++x) put(line + x * 3, colour(g_edges.left), g_edges.light[size_t(left - 1 - x)]);
        }
        if (const int from = std::max(right, clip.left); from < clip.right) {
            const int dark = std::clamp(right + kGlow, from, clip.right);
            for (int x = from; x < dark; ++x) put(line + x * 3, colour(g_edges.right), g_edges.light[size_t(x - right)]);
            std::memset(line + dark * 3, 0, size_t(clip.right - dark) * 3);
        }
    }
}
} // namespace

int logical_width(const Settings& s, int window_w, int window_h) {
    return s.aspect == Aspect::Wide ? layout::logical_width(window_w, window_h) : kNarrow;
}
void draw_room_ground(addr sprite, addr surface, addr changed_area, int x, int y, uint32_t light) {
    if (g_width > kNarrow) draw_room_edges(sprite, surface, x, y);
    thiscall(function::kDrawSpriteInView, sprite, {surface, changed_area, uint32_t(x), uint32_t(y), light});
}
void draw_building_site(addr picture, addr surface, int y) {
    int x = 0;
    if (g_width > kNarrow) {
        thiscall(function::kClearSurface, surface);
        x = (ref<Surface>(surface).width() - ref<sim::Picture>(picture).width()) / 2;
    }
    thiscall(function::kDrawPicture, picture, {surface, uint32_t(x), uint32_t(y), kWholePicture, kWholePicture, 0, 0});
}
int extra_pizza_width() { return g_page.art ? dx() : 0; }
View current_view() {
    return g_shown_wide ? View{0, g_width, true} : View{};
}
void install_widescreen(int width, SceneLoader load_scene) {
    if (width <= kNarrow) return;
    g_width = std::min(width, layout::kMaxWidth) & ~1;
    ref<int32_t>(kViewWidth) = ref<int32_t>(kBaseViewWidth) = g_width - layout::kSidebar;
    g_flip = hook(function::kFlip, "flip", flip, 0);
    g_scene_change = hook(function::kChangeScene, "scene change", scene_change, 0);
    g_open_view = hook(function::kOpenView, "open view", open_view, 4);
    g_create_window = hook(function::kCreateWindow, "create window", create_window, 16);
    g_set_zoom = hook(function::kSetZoom, "set zoom", set_zoom, 4);
    g_max_zoom = hook(function::kMaxZoom, "max zoom", max_zoom, 0);
    g_map_limits = hook(function::kSetMapLimits, "map limits", map_limits, 0);
    g_can_place = hook(function::kCanPlace, "can place", can_place, 24);
    hook(function::kUpperLeftCell, "left corner", corner<false>, 12);
    hook(function::kUpperRightCell, "right corner", corner<true>, 12);
    if (load_scene) {
        g_load_scene = std::move(load_scene);
        g_create_picture_window = hook(function::kCreatePictureWindow, "create picture window", create_picture_window, 8);
        g_add_element = hook(function::kAddElement, "add element", add_element, 8);
        g_element_position = hook(function::kPlaceOfElement, "element position", element_position, 12);
        g_element_rect = hook(function::kAreaOfElement, "element rect", element_rect, 8);
        g_move_element = hook(function::kMoveElement, "move element", move_element, 12);
        g_fits_dough = hook(function::kFitsOnDough, "fits dough", fits_dough, 12);
        g_drop_new = hook(function::kDropInNewRecipe, "drop ingredient", drop_new, 0);
        g_drop_editor = hook(function::kDropInEditor, "drop ingredient", drop_editor, 0);
        g_show_loading = hook(function::kShowLoading, "show loading", show_loading, 0);
    }
    log::info(log::Cat::App, "wide view: {}x{}", g_width, kHeight);
}
} // namespace pc2::game
