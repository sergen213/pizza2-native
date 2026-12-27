// The view of a map. Everything is drawn into the library's buffer, from the back to the front, and only where something has changed.
#include <algorithm>
#include <array>
#include <cmath>
#include "sim/building.h"
#include "sim/ad_campaign.h"
#include "sim/car.h"
#include "sim/company.h"
#include "sim/drawing_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_picture.h"
#include "sim/map_ports.h"
#include "sim/map_walk.h"
#include "sim/palette.h"
#include "sim/person.h"
#include "sim/picture.h"
#include "sim/player.h"
#include "sim/surface.h"
#include "sim/view_rows.h"

namespace pc2::sim {
namespace {
ChangedArea& changed_area() { return *drawing_ports().changed_area(); }
Rect united(const Rect& a, const Rect& b) {
    return {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
}
Rect box(int32_t left, int32_t top, int32_t width, int32_t height) { return {left, top, left + width, top + height}; }
constexpr int32_t kNight = 0xa0, kLampsWithLateLight = 0x78, kSignsWithLateLight = 0x8c; // lights are on when the daylight is not brighter
constexpr uint32_t kWhite = 0xffffff;
constexpr int32_t kObjects = 1;                     // the layer
bool g_only_seen_lines = false;
} // namespace

// ---- the library's buffer --------------------------------------------------------------------------------------
void SpriteLibrary::create_view(Surface& parent, int32_t width, int32_t height, Surface* new_target, int32_t x, int32_t y) {
    constexpr int32_t kSpans = 15, kPixelBytes = 3;
    // The original would keep a buffer of the same size, but compares its bytes with pixels.
    host().destroy(view_buffer().get());
    Ptr<ChangedArea>& changed = drawing_ports().changed_area();
    if (changed && (changed->width() != width || changed->height() != height)) {
        host().destroy(changed.get());
        changed = nullptr;
    }
    width += width & 1;
    if (!changed) {
        changed = static_cast<ChangedArea*>(host().allocate(ChangedArea::kBytes));
        changed->vtable() = host().vtable(Class::ChangedArea);
        changed->create(width, height, kSpans);
    }
    view_buffer() = static_cast<Sprite*>(host().allocate(Sprite::kBytes));
    view_buffer()->vtable() = host().vtable(Class::Sprite);
    view_buffer()->create(kPixelBytes * width, height, 0, 8, 0);
    if (!view()) view() = parent.new_child();
    view()->aim_at(reinterpret_cast<uint16_t*>(view_buffer()->pixels()), uint16_t(width), uint16_t(height), 2 * kPixelBytes * width, false);
    if (new_target) target() = new_target;
    target_x() = x;
    target_y() = y;
}
void SpriteLibrary::compose() {
    view_buffer()->compose(*target(), changed_area(), view_buffer()->pixels(), target_x(), target_y(), drawing_ports().zoom());
}

// ---- cells from back to front ----------------------------------------------------------------------------------
Map::Walk Map::walk(Rect& area) {
    Walk w{};
    drawing_ports().left_corner(*this, area, w.column, w.row);
    drawing_ports().right_corner(*this, area, w.last_column, w.last_row);
    if (const Cell* const c = cell(w.column + 1, w.row); c && area.left < c->x) --w.column;
    if (const Cell* const c = cell(w.column + 1, w.row); c && area.top <= c->y + cell_height()) {
        --w.column;
        --w.last_row;
        w.row_is_next = 1;
    }
    for (;;) {
        const Cell* const first = cell(w.column, w.row);
        const Cell* const last = cell(w.last_column, w.last_row);
        if (!first || !last || first->y >= last->y) return w;
        --w.last_row;
    }
}
Rect Map::view_area() {
    const Size view = drawing_ports().view_size();
    return {view_x() - two_cells_wide(), view_y() - two_cells_high(), view_x() + two_cells_wide_again() + view.width,
        view_y() + three_cells_high() + view.height};
}
int32_t Map::lines_in(const Rect& area) {
    const int32_t line = cell_height() >> 1;
    return (area.bottom - area.top) / line + three_cells_high() / line + 3;
}

// ---- what lies on a cell ---------------------------------------------------------------------------------------
void Map::draw_sprite(const Cell& c, Sprite* sprite) {
    if (!sprite) return;
    const Point at = place_in_view(c, *sprite);
    sprite->draw_in_view(*canvas(), changed_area(), at.x, at.y, Sprite::kDaylight);
}
void Map::light_up(const Cell& c, Sprite* lights) {
    if (!lights) return;
    const Point at = place_in_view(c, *lights);
    lights->light_up(*canvas(), changed_area(), at.x, at.y);
}
namespace {
void recolour(Sprite& s, uint8_t variant) { if (variant && s.palette()) drawing_ports().recolour(*s.palette(), variant - 1); }
} // namespace
void Map::draw_lights(const Cell& c) {
    CellState& s = *c.state;
    const int32_t sprite = s.object.sprite, late = s.number & 7; // not all windows at once
    constexpr int32_t kFirstLamp = 0x6e8, kLastLamp = 0x6f3, kFirstSign = 0x6f4, kLastSign = 0x6fb, kFirstDark = 0x868, kLastDark = 0x87d;    // pictures
    const auto is = [&](int32_t first, int32_t last) { return sprite >= first && sprite <= last; };
    const int32_t daylight = drawing_ports().daylight();
    uint8_t& lights = s.flags[2];
    if (is(kFirstDark, kLastDark)) lights = 0;
    if (daylight > late + kNight || lights == 1) return;
    if (is(kFirstLamp, kLastLamp) && daylight > late + kLampsWithLateLight) return;
    if (is(kFirstSign, kLastSign) && daylight > late + kSignsWithLateLight) return;
    const LibrarySprite& entry = library()->sprites()[sprite];
    if (entry.lights) {
        recolour(*entry.lights, s.flags[1]);
        draw_sprite(c, entry.lights.get());
    }
    light_up(c, entry.glow.get());
}
void Map::draw_layer(Cell& cell, int32_t layer, Depth depth) {
    Layer& l = cell.state->layer(layer);
    Sprite* const sprite = library()->sprite(l.sprite);
    if (!sprite) return;
    if (depth != Depth::All) {
        const int32_t bottom = place_in_view(cell, *sprite).y + view_y() + sprite->position().y + sprite->picture().height;
        if ((bottom <= middle(cell).y) != (depth == Depth::BehindPeople)) return;
    }
    const auto draw = [&](CellAnimation& a, Image::Figure way) {
        AnimationSet& set = *a.kind->set;
        const Point at = place_in_view(cell, set);
        set.draw_in_view(*canvas(), changed_area(), a.animation, at.x, at.y, way, 0);
        set.advance(a.animation, map_ports().game_ms());
    };
    CellAnimation* const begin = l.animations.get();
    CellAnimation* const end = begin + std::max(l.animation_count, 0);
    CellAnimation* const instead = std::find_if(begin, end, [](const CellAnimation& a) { return a.runs && a.kind->place == SpriteAnimation::Instead; });
    if (instead != end) draw(*instead, Image::Figure::Shadow);
    else {
        if (begin != end) recolour(*sprite, cell.state->flags[1]);
        draw_sprite(cell, sprite);
    }
    for (CellAnimation* a = begin; a != end; ++a) {
        AnimationSet& set = *a->kind->set;
        const bool by_chance = a->kind->runs_from_start == SpriteAnimation::kSometimes;
        if (a->runs) {
            if (a->kind->place == SpriteAnimation::OnTop) draw(*a, Image::Figure::Plain);
            if (by_chance && !(a->animation >= 0 && a->animation < set.capacity() && set.animations()[a->animation].running)) a->runs = 0;
        } else if (by_chance && int32_t(random().in_range(1, 10'000)) <= drawing_ports().decoration_chance()) {
            a->runs = 1;
            set.start_segment(a->animation, 0, true);
        }
    }
    if (instead == end && layer == kObjects) draw_lights(cell);
}
void Map::draw_marks(const Cell& c, Task task) {
    Sprite* const sprite = library()->sprite(is_room() ? c.state->marks : c.state->object.sprite);
    if (!sprite) return;
    if (is_room() && task == Task::Draw) return draw_sprite(c, sprite);
    Point at = place_in_view(c, *sprite);
    at.x += sprite->position().x;
    at.y += sprite->position().y;
    const Size size = sprite->picture();
    if (is_room()) return changed_area().add(box(at.x, at.y, size.width, size.height));

    constexpr int32_t kSigns = 7, kFirstFrame = 16, kPhone = 0; // the telephone has a frame for every step of a call, from 0 on
    AnimationSet& signs = *library()->signs();
    const int32_t sign_width = signs.bounds().width;
    if (task == Task::Collect) {
        if (drawing_ports().changed_area()) changed_area().add(box(at.x + (size.width >> 1) - (8 * sign_width >> 1), at.y, 8 * sign_width, size.height));
        return;
    }
    const auto shown = [&](int32_t sign) { return c.state->marks >> sign & 1; };
    int32_t count = 0;
    for (int32_t i = 0; i < kSigns; ++i) count += shown(i);
    at.x += (size.width >> 1) - (count * sign_width >> 1);
    const int32_t animation = library()->building_signs();
    for (int32_t i = 0; i < kSigns; ++i) {
        if (!shown(i)) continue;
        signs.set_frame(animation, i == kPhone ? c.state->flags[0] : kFirstFrame + i);
        signs.draw_in_view(*canvas(), changed_area(), animation, at.x, at.y, Image::Figure::Plain, kWhite);
        at.x += sign_width;
    }
}
void Map::draw_dirt(const Cell& c) {
    constexpr int32_t kFrames = 10;                 // of every kind; the first tens are the four places on a cell
    constexpr Point kPlaces[] = {{2, -32}, {-6, -28}, {-14, -32}, {-6, -36}};
    AnimationSet& dirt = *library()->dirt();
    const int32_t animation = library()->dirt_animation();
    for (const uint8_t value : c.state->flags) {
        if (value < kFrames) continue;
        const int32_t place = std::min(value / kFrames, 4);
        dirt.set_frame(animation, value - place * kFrames);
        const AnimationSet::Bounds size = dirt.bounds();
        const Point m = middle(c);
        dirt.draw_in_view(*canvas(), changed_area(), animation, m.x - (size.width >> 1) - view_x() + kPlaces[place - 1].x,
            m.y - (size.height >> 1) - view_y() + kPlaces[place - 1].y,
                          Image::Figure::Plain, kWhite);
    }
}

// ---- people and cars -------------------------------------------------------------------------------------------
namespace {
constexpr int32_t kBubbleDistance = 3;              // above a head
bool is_hidden(Figure& f) { return f.flags() & Figure::kHidden; }
int32_t bubble(Figure& f) { return f.bubble(); }
int32_t second_bubble(Figure& f) { return f.second_bubble(); }
Car* car_of(Figure& f) { return f.owner() ? nullptr : reinterpret_cast<Car*>(f.car().get()); }
AnimationSet* lights_of(SpriteLibrary& l, Car& c) { return l.people(2, Car::kModels + c.model()).get(); }
Rect frame_place(AnimationSet& set, int32_t animation, Point at) {
    int32_t left = 0, top = 0;
    const AnimationSet::FrameBox frame = set.frame_box(animation);
    set.frame_corner(animation, left, top);
    return box(at.x + left, at.y + top, frame.width, frame.height);
}
Point position_of(Figure& f) {
    Point p{0, 0};
    f.animations()->position(f.animation(), p.x, p.y);
    return p;
}
} // namespace
Rect Map::place_of(Figure& f) {
    const Point at = position_of(f);
    const Rect place = frame_place(*f.animations(), f.animation(), at);
    Car* const car = car_of(f);
    AnimationSet* const lights = car ? lights_of(*library(), *car) : nullptr;
    if (!lights) return place;
    lights->set_frame(car->lights(), f.animations()->frame(f.animation()));
    return united(place, frame_place(*lights, car->lights(), at));
}
void Map::add_bubble(Figure& f, Rect& place) {
    AnimationSet& signs = *library()->signs();
    Point head = position_of(f);
    head.x -= view_x();
    head.y -= view_y();
    f.animations()->add_frame_corner(f.animation(), head.x, head.y);
    const int32_t width = signs.canvas_width(), height = signs.canvas_height();
    place = united(place, box(head.x - (width >> 2) + view_x(), head.y - height - kBubbleDistance + view_y(), width, height));
}
void Map::collect(const Rect& r) { changed_area().add({r.left - view_x(), r.top - view_y(), r.right - view_x(), r.bottom - view_y()}); }

void Map::draw_figures(Cell& c, Image::Figure way) {
    const int32_t zoom = drawing_ports().zoom();
    if (zoom == 2) return;                          // too small
    Surface& surface = *canvas();
    ChangedArea& changed = changed_area();
    const bool first_pass = way == Image::Figure::Mark;
    for (Figure* figure = c.state->figures.get(); figure; figure = figure->next_on_cell().get()) {
        if (is_hidden(*figure)) continue;
        const Point at = position_of(*figure);
        const Point in_view{at.x - view_x(), at.y - view_y()};
        AnimationSet& set = *figure->animations();
        const int32_t animation = figure->animation();
        const uint32_t outline = way == Image::Figure::Outline ? 0xffff : 0; // yellow
        link_colour() = int32_t(outline);
        if (&set == library()->explosion().get()) set.draw_in_view(surface, changed, animation, in_view.x, in_view.y, Image::Figure::Plain, outline);
        else if (Car* const car = car_of(*figure)) {
            if (first_pass) {
                set.draw_in_view(surface, changed, animation, in_view.x, in_view.y, Image::Figure::Plain, outline);
                if (AnimationSet* const lights = lights_of(*library(), *car)) {
                    lights->set_frame(car->lights(), set.frame(animation));
                    lights->light_up(surface, changed, car->lights(), in_view.x, in_view.y);
                }
            }
        } else if (zoom == 0) {
            set.draw_in_view(surface, changed, animation, in_view.x, in_view.y, way, outline);
            constexpr int32_t kShadowX = 64, kShadowY = 77;     // the feet in its picture
            if (Sprite* const shadow = drawing_ports().person_shadow().get(); shadow && first_pass)
                shadow->cast_shadow(surface, feet_x() + in_view.x - kShadowX, feet_y() + in_view.y - kShadowY);
        } else if (first_pass) set.draw_in_view(surface, changed, animation, in_view.x, in_view.y, Image::Figure::Plain, outline);

        if (bubble(*figure) == -1 || bubble(*figure) == 0) continue;
        AnimationSet& signs = *library()->signs();
        Point head = in_view;
        set.add_frame_corner(animation, head.x, head.y);
        head.x -= signs.canvas_width() >> 2;
        head.y -= signs.canvas_height() + kBubbleDistance;
        link_colour() = kWhite;
        for (const int32_t frame : {bubble(*figure), second_bubble(*figure)}) {
            if (frame == -1) break;
            signs.set_frame(figure->person(), frame);
            signs.draw_in_view(surface, changed, figure->person(), head.x, head.y, way, kWhite);
        }
    }
}
void Map::collect_figures(Cell& c) {
    if (drawing_ports().zoom() == 2) return;
    constexpr Rect kShadow{-7, -6, 25, 6};
    for (Figure* f = c.state->figures.get(); f; f = f->next_on_cell().get()) {
        Rect place = f->drawn();
        if (!is_hidden(*f)) {
            place = place_of(*f);
            if (!car_of(*f)) {
                const Point at = position_of(*f), feet{at.x + feet_x(), at.y + feet_y()};
                collect({feet.x + kShadow.left, feet.y + kShadow.top, feet.x + kShadow.right, feet.y + kShadow.bottom});
            }
            if (bubble(*f) != -1 && bubble(*f) != 0) {
                library()->signs()->set_frame(f->person(), bubble(*f));
                add_bubble(*f, place);
            }
        }
        collect(united(place, f->drawn()));
        f->drawn() = place;
    }
}
void Map::put_figures_on_cells(bool keep_places) {
    for (int32_t i = 0; i < state_count(); ++i) states()[i].figures = nullptr;
    for (Figure* f = figures().get(); f; f = f->next().get()) {
        Point at = position_of(*f);
        if (!keep_places) {
            f->drawn() = place_of(*f);
            if (bubble(*f) != -1 && !is_hidden(*f)) add_bubble(*f, f->drawn());
        }
        if (at.x == -1) continue;                   // nowhere
        if (f->animations() == library()->angel()) at.y = f->owner()->counter(); // it flies above its place
        Cell* const c = f->is_car() ? cell_at(at.x + kWheelsX, at.y + kWheelsY, From::Map) : cell_at(at.x + feet_x(), at.y + feet_y(), From::Map);
        if (c && c->state) put_in_drawing_order(*c, *f);
    }
}

// ---- changes ---------------------------------------------------------------------------------------------------
bool Map::shows_ghost_on(const Cell& c) {
    return drawing_ports().shows_ghost() && !hides_ghost() && is_placing() && ghost() && c.state->number == ghost()->state->number &&
           library()->sprites()[ghost_sprite()].layer == kObjects;
}
void Map::collect_changes() {
    if (is_placing()) {
        Cell* const c = game().can_be_placed() ? cell(game().placed_column(), game().placed_row()) : nullptr;
        drawing_ports().shows_ghost() = c && c->state;
        if (c && c->state) set_ghost(*c);
        if (!game().can_be_placed()) {
            if (game().placed_column() != -1)
                if (Sprite* const s = library()->sprite(ghost()->state->object.sprite)) {
                    const Point at = place_in_view(*ghost(), *s);
                    changed_area().add(box(at.x + s->position().x, at.y + s->position().y, s->picture().width, s->picture().height));
                }
            game().placed_column() = game().placed_row() = -1;
        }
    }
    if (changed()) {
        const Size view = drawing_ports().view_size();
        changed_area().add({0, 0, view.width, view.height});
        changed() = 0;
        return put_figures_on_cells(false);
    }
    put_figures_on_cells(true);
    Rect area = view_area();
    bool stop = false;
    for_cells(area, lines_in(area), [&](Cell& c) {
        if (stop) return;
        const Layer& objects = c.state->object;
        for (int32_t i = 0; i < objects.animation_count; ++i) {
            AnimationSet& set = *objects.animations[i].kind->set;
            const Point at = place_in_view(c, set);
            const AnimationSet::Bounds b = set.bounds();
            changed_area().add(box(at.x + b.left, at.y + b.top, b.width, b.height));
        }
        collect_figures(c);
        if (!shows_ghost_on(c)) return;
        Sprite* const s = library()->sprite(ghost_sprite());
        if (!s) { stop = true; return; }
        const Point at = place_in_view(*ghost(), *s);
        const Rect place = box(at.x + s->position().x, at.y + s->position().y, s->picture().width, s->picture().height);
        Rect& before = drawing_ports().ghost_area();
        changed_area().add(place);
        if (before.right != -1) changed_area().add(before);
        before = place;
    });
    if (stop || is_room()) return;
    AnimationSet& planes = *library()->planes();
    constexpr int32_t kBorder = 10;
    for (int32_t company = 0; company < kCompanies; ++company) {
        const int32_t plane = library()->company_planes()[company];
        if (plane < 0 || plane >= planes.capacity() || !planes.animations()[plane].running) continue;
        Point at{0, 0};
        planes.position(plane, at.x, at.y);
        Rect place = frame_place(planes, plane, at);
        place.left -= kBorder;
        place.top -= kBorder;
        collect(place);
    }
}

// ---- the whole view --------------------------------------------------------------------------------------------
Point Map::place_in_picture(int32_t x, int32_t y) {
    return {cell_width() * map_ports().view_columns() - view_min_x() - 256 + x, cell_height() * map_ports().view_rows() - view_min_y() - 128 + y};
}
void Map::draw_ground(const Rect& clip) {
    if (is_room() && ground()) {
        const int32_t x = view_min_x() - kRoomCell * map_ports().view_columns() - view_x(),
            y = view_min_y() - cell_height() * map_ports().view_rows() - view_y();
        drawing_ports().draw_room_ground(*ground(), *canvas(), changed_area(), x - clip.left, y - clip.top);
        if (floor()) floor()->draw_in_view(*canvas(), changed_area(), x - clip.left, y - clip.top, Sprite::kDaylight);
    } else if (picture()) {
        const Point from = place_in_picture(view_x() + clip.left, view_y() + clip.top);
        drawing_ports().draw_picture_ground(*picture(), *canvas(), changed_area(), from.x, from.y);
    }
}
// In smaller views compose() reads only every second or fourth line. The original draws the others, too, which takes most of the time of such a picture.
void draw_only_seen_lines(bool on) { g_only_seen_lines = on; }
void Map::leave_out_lines() {
    const int32_t zoom = drawing_ports().zoom();
    if (!zoom || !g_only_seen_lines) return;
    ChangedArea& changed = changed_area();
    for (int32_t y = 0; y < changed.height(); ++y) if (y & ((1 << zoom) - 1)) changed.line(y)->left = ChangedArea::Span::kNone;
    if (zoom == 2) {                                // draw_figures() draws nobody
        seen_columns = 1 << zoom;
        return;
    }
    // The outline of a bubble depends on what is drawn on the lines above and below. People have none in this view.
    for (Figure* f = figures().get(); f; f = f->next().get()) if (!is_hidden(*f) && bubble(*f) != -1 && bubble(*f) != 0) collect(f->drawn());
}
void Map::draw(const Rect& clip) {
    while (changed_parts().live > 0) {
        Rect* const part = changed_parts().at<Rect>(0);
        drawing_ports().bake_ground(*this, part);
        host().release(part);
        changed_parts().remove(0);
    }
    if (draws_footpaths() || draws_roads()) changed() = 1;
    if (view_x() != wanted_view_x() || view_y() != wanted_view_y()) {
        view_x() = wanted_view_x();
        view_y() = wanted_view_y();
        changed() = 1;
    }
    canvas() = library()->view();
    const bool draws_all = changed();
    collect_changes();
    const struct AllColumnsAgain { ~AllColumnsAgain() { seen_columns = 1; } } at_the_end;
    if (draws_all) leave_out_lines();
    canvas()->set_clip(clip.left, clip.top, clip.right, clip.bottom);
    if (draws_ground()) draw_ground(clip);
    draw_ranges(game(), *this);

    using Way = Image::Figure;
    Rect area = view_area();
    const int32_t lines = lines_in(area);
    bool stop = false;
    if (draws_objects()) {
        for_cells(area, lines, [&](Cell& c) {
            if (stop) return;
            const bool has_object = c.state->object.sprite >= 0;
            if (is_room()) {
                if (has_object) draw_layer(c, kObjects, Depth::All);
                draw_figures(c, Way::Plain);
                if (c.state->marks != -1) draw_marks(c, Task::Draw);
                draw_dirt(c);
            } else {
                if (has_object) draw_layer(c, kObjects, Depth::BehindPeople);
                draw_figures(c, Way::Mark);
                draw_layer(c, kObjects, Depth::BeforePeople);
                if (c.state->marks > 0) draw_marks(c, Task::Draw);
            }
            if (!shows_ghost_on(c)) return;
            Sprite* const s = library()->sprite(ghost_sprite());
            if (s) draw_sprite(c, s);
            else stop = true;
        });
        if (stop) return;
    }
    if (!is_room()) {
        // People are only marks up to now. Where something hides them, they get an outline; then what is left of the marks gets their colours,
        // from the front to the back, so that nobody is drawn over somebody before him.
        for_cells(area, lines, [&](Cell& c) { draw_figures(c, Way::Outline); });
        area = view_area();
        area.top = area.bottom;
        Walk w = walk(area);
        for (int32_t i = 0; i < lines; ++i, w.previous())
            for (int32_t column = w.column, row = w.row; column <= w.last_column; ++column, --row)
                if (Cell* const c = cell(column, row); c && c->state) {
                    draw_figures(*c, Way::InMarks);
                    if (drawing_ports().zoom() != 2) forget_figures(*c);
                }
    }
    if (draws_footpaths()) draw_graph(Graph::Footpaths);
    if (draws_roads()) draw_graph(Graph::Roads);
    if (!is_room()) draw_planes();
    drawing_ports().compose(*library());
    canvas() = nullptr;
    changed_area().clear();
}
void Map::draw_planes() {
    AnimationSet& planes = *library()->planes();
    for (int32_t i = 0; i < kCompanies; ++i) {
        Player* const player = game().player(i).get();
        const int32_t plane = library()->company_planes()[i];
        if (!player || plane < 0 || plane >= planes.capacity() || !planes.animations()[plane].running) continue;
        Company* const company = game().company_or_none(player->company());
        if (!company) continue;
        Point at{0, 0};
        planes.position(plane, at.x, at.y);
        at.x -= view_x();
        at.y -= view_y();
        planes.draw_in_view(*canvas(), changed_area(), plane, at.x, at.y, Image::Figure::Shadow, 0);

        List& campaigns = company->campaigns();
        int32_t n = 0;
        while (n < campaigns.live && campaigns.at<AdCampaign>(n)->kind() != AdCampaign::Kind::Company) ++n;
        if (n >= campaigns.live || !campaigns.at<AdCampaign>(n)->running()) continue;
        constexpr int32_t kSides[] = {3, 1, 0, 3, 1, 5, 2}; // by sequence; it only flies along the axes of the grid
        const int32_t sequence = planes.named_sequence(plane), side = sequence >= 0 && sequence < int32_t(std::size(kSides)) ? kSides[sequence] : sequence;
        const auto label = [&](AnimationSet& set, int32_t animation, int32_t frame) {
            set.set_frame(animation, frame);
            set.draw_in_view(*canvas(), changed_area(), animation, at.x, at.y, Image::Figure::Plain, 0);
        };
        label(*library()->plane_shield(side), library()->plane_shield_animation(i, side), company->colour_index());
        label(*library()->plane_label(side), library()->plane_label_animation(i, side), company->logo());
    }
}

// ---- ranges of branches ----------------------------------------------------------------------------------------
void Map::draw_range(int32_t x, int32_t y, int32_t radius, int32_t colour) {
    if (radius < 1) return;
    constexpr int32_t kFirstRing = 100, kDistance = 50, kMargin = 20, kCircle = 360, kQuarter = 90;
    constexpr std::array kDots{48, 72, 90, 120, 120, 120, 180, 180, 180, 180, 180, 180};
    static const auto kSine = [] {
        std::array<double, kQuarter + 1> sine{};
        // as rough as in the original
        for (int32_t i = 0; i <= kQuarter; ++i) sine[size_t(i)] = double(std::sin(static_cast<long double>(i * (3.1415926 / 180))));
        return sine;
    }();
    const auto sine = [](int32_t degrees) {
        degrees %= kCircle;
        const double s = kSine[size_t(degrees % (kCircle / 2) <= kQuarter ? degrees % (kCircle / 2) : kCircle / 2 - degrees % (kCircle / 2))];
        return degrees < kCircle / 2 ? s : -s;
    };
    const int32_t light = std::max(drawing_ports().daylight(), kNight);
    const auto ring = [&](int32_t r, size_t number, bool outer) {
        Sprite* const dot = drawing_ports().range_dots(outer)[colour].get();
        const int32_t step = kCircle / kDots[number];
        for (int32_t angle = 0; angle < kCircle; angle += step) {
            const int32_t dx = whole(r * sine(angle) * 2), dy = whole(r * sine(angle + kQuarter));
            dot->draw_in_view(*canvas(), changed_area(), x - view_x() - 8 + dx, y - view_y() - 8 + dy, light);
        }
    };
    size_t number = 0;
    for (int32_t r = kFirstRing; r < radius - kMargin; r += kDistance) ring(r, ++number, false);
    ring(radius, number, true);
}

// ---- graphs ----------------------------------------------------------------------------------------------------
namespace {
struct LinkColours { uint32_t from, to; };          // of the two halves of a link
LinkColours colours_of(Graph g) { return g == Graph::Roads ? LinkColours{0xa000, 0xff} : LinkColours{0xffff, 0xffff}; }
} // namespace
void Map::draw_links(Graph g, const Node& from) {
    const LinkColours colours = colours_of(g);
    for (const int16_t link : from.links) {
        if (link == -1) continue;
        const Node& to = *node(g, link);
        canvas()->draw_line_in_view(from.x - view_x(), from.y - view_y(), to.x - view_x(), to.y - view_y(), colours.from, colours.to);
    }
}
void Map::draw_graph(Graph g) {
    host().enter(path_section());
    if (const Node* const chosen = chosen_node().get()) {
        const LinkColours colours = colours_of(link_colour() == 0xffff ? Graph::Footpaths : Graph::Roads);
        canvas()->draw_line_in_view(chosen->x - view_x(), chosen->y - view_y(), pointed_at()->x, pointed_at()->y, colours.from, colours.to);
    }
    // The place of the person or the building that the player has chosen, and where one can go from there.
    const Node* place = nullptr;
    if (!is_room()) {
        Person* const person = game().shown_person().get();
        if (person && person->figure()) place = person->figure()->node().get();
        if (!place && game().shown_building()) place = node_with_id(Graph::Footpaths, game().shown_building()->door());
    }
    for (int32_t i = 0; i < node_count(g); ++i) {
        const Node& n = nodes(g)[i];
        draw_links(g, n);
        uint32_t colour = kWhite;
        if (is_room()) {
            const int32_t object = cell(n.cell)->state->object.sprite;
            colour = n.flags ? 0xff0000 : object == kTaken ? 0xff : object == kNoSprite ? 0xffff : 0xa000;
        } else if (place) {
            if (place->index == i) colour = 0xff00;
            else if (place->leads_to(i)) colour = 0xff;
        }
        draw_cross(n.x - view_x(), n.y - view_y(), colour);
    }
    host().leave(path_section());
}
void Map::draw_cross(int32_t x, int32_t y, uint32_t colour) {
    for (int32_t dy = -2; dy <= 2; ++dy) for (int32_t dx = -2; dx <= 2; ++dx) if (std::abs(dx) + std::abs(dy) <= 2)
        canvas()->plot_in_view(x + dx, y + dy, to_16_bits(colour));
}
} // namespace pc2::sim
