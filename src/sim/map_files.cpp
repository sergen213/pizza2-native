// Maps in the files of Isokarten and in saved games, and figures in saved games. Formats: docs/resource-formats.md.
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include "sim/archives.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/picture.h"
#include "sim/stream.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
constexpr int32_t kVersion = 17, kSkip = 1, kCell = 0;
constexpr uint32_t kSpriteName = 50;
constexpr int32_t kFirstTree = 0x64c, kLastTree = 0x66d, kBlinker = 0x6a2;
constexpr int32_t kFirstVersionWithTwoClaims = 42;
template <class T> T* new_objects(int32_t n) { return static_cast<T*>(host().allocate(uint32_t(n) * sizeof(T))); }

void load_node(Reader& r, Node& n, int32_t index) {
    r.get(n.flags);
    r.get(n.id);
    n.index = uint16_t(index);
    r.get(n.kind);
    r.get<uint8_t>();
    r.get(n.cell);
    r.get(n.x);
    r.get(n.y);
    r.get(n.links);
    r.get(n.unused_24);
    n.flags = 0;
}
void save_node(Writer& w, const Node& n) {
    w.put(n.flags);
    w.put(n.id);
    w.put(n.kind);
    w.put(uint8_t(0));
    w.put(n.cell);
    w.put(n.x);
    w.put(n.y);
    w.put(n.links);
    w.put(n.unused_24);
}
Archives& archives_of(SpriteLibrary& l) { return *from_address<Archives>(l.container()); }
// The object is there even when the file is missing.
Sprite* load_ground(SpriteLibrary& l, const char* file) {
    auto* const s = static_cast<Sprite*>(host().allocate(Sprite::kBytes));
    s->vtable() = host().vtable(Class::Sprite);
    s->create(drawing_ports().display_surface(), archives_of(l), file, false, false);
    return s;
}
Picture* load_city_picture(SpriteLibrary& l) {
    char file[256];
    drawing_ports().city_picture_name(file);
    auto* const p = static_cast<Picture*>(host().allocate(Picture::kBytes));
    p->vtable() = host().vtable(Class::Picture);
    p->create(drawing_ports().display_surface(), archives_of(l), file);
    return p;
}
// Files of Isokarten name their sprites. The name counts when it is not the one of the index.
int32_t load_sprite_index(Reader& r, SpriteLibrary& library, bool names) {
    const int32_t index = library.present_index(r.get<int32_t>());
    if (!names || index < 0) return index;
    char name[kSpriteName];
    r.read(name, sizeof name);
    if (!std::strcmp(name, library.sprites()[index].name)) return index;
    const int32_t found = library.find(name);
    if (found == -1) map_ports().report_unknown_sprite(name);
    return found;
}
} // namespace

// ---- animations of the cells ---------------------------------------------------------------------------------
void Map::load_animations(Layer& layer, int32_t sprite) {
    layer.animation_count = library()->animation_count(sprite);
    layer.animations = layer.animation_count > 0 ? new_objects<CellAnimation>(layer.animation_count) : nullptr;
    for (int32_t i = 0; i < layer.animation_count; ++i) {
        CellAnimation& a = layer.animations[i];
        SpriteAnimation& kind = *library()->animation(sprite, i);
        AnimationSet& set = *kind.set;
        a.kind = &kind;
        a.runs = kind.detail <= library()->detail() && kind.runs_always == 1 && kind.runs_from_start == 1;
        a.animation = set.add(-1);
        if (!a.runs) continue;
        set.start(a.animation, -1);
        // Not all of them in step.
        constexpr int kFramesOfTree = 12, kFramesOfBlinker = 32;
        if (sprite >= kFirstTree && sprite <= kLastTree) set.set_frame(a.animation, random().next() % kFramesOfTree);
        if (sprite == kBlinker) set.set_frame(a.animation, random().next() % kFramesOfBlinker);
    }
}
void drop_animations(Layer& layer) {                        // their places in the sets stay used
    const Locked lock(map_ports().map_lock());
    if (layer.animation_count <= 0) return;
    host().release(layer.animations.get());
    layer.animation_count = 0;
}

// ---- maps ----------------------------------------------------------------------------------------------------
void Map::create(SpriteLibrary& all, Reader& r) {
    begin(all);
    load(r);
    show_after_loading();
}
void Map::create(SpriteLibrary& all, const char* file) {
    begin(all);
    map_ports().read_map_file(file, [&](Reader& r) { load(r); });
    show_after_loading();
}
void Map::begin(SpriteLibrary& all) {
    stations().create(0);
    changed_parts().create(0);
    library() = &all;
    canvas() = nullptr;
    picture() = nullptr;
    ground() = nullptr;
    floor() = nullptr;
    shown() = 1;
}
void Map::show_after_loading() {
    set_view_margins();
    map_ports().set_view_limits(*this);
    move_view(view_x(), view_y());
    view_x() = wanted_view_x();
    view_y() = wanted_view_y();
    drop_hidden_cells({map_ports().view_columns(), map_ports().view_rows()});
    if (!is_room()) drawing_ports().bake_ground(*this, nullptr);
}
// A style lists cells and the sprites for their object layer, and names the ground.
void Map::apply_style(RoomSize size, Style style) {
    static constexpr const char *kSizes[] = {"KLEIN", "MITTEL", "GROSS", "EINF"}, *kStyles[] = {"EINF", "RUST", "MODE", "EDEL", "ROH"};
    char file[64];
    std::snprintf(file, sizeof file, "Iso_Filiale_%s_%s.sty", kStyles[int32_t(style)], kSizes[int32_t(size)]);
    const Locked lock(map_ports().view_lock());
    const auto apply = [&](Reader& r, Reader* bare) {
        if (bare) bare->read(picture_name(), kNameBytes);
        r.read(picture_name(), kNameBytes);
        for (;;) {
            // Of the file for a room without furniture only the numbers of the cells matter.
            int32_t number = r.get<int32_t>();
            if (bare) number = bare->get<int32_t>();
            if (number == -1) return;
            if (bare) bare->get<int32_t>();
            const int32_t sprite = r.get<int32_t>();
            if (CellState* const s = cell(number)->state.get()) s->object.sprite = library()->present_index(sprite);
        }
    };
    if (style == Style::Simple && size == RoomSize::Middle)
        map_ports().read_map_file("Iso_Filiale_ROH_MITTEL.sty", [&](Reader& bare) { map_ports().read_map_file(file, [&](Reader& r) { apply(r, &bare); }); });
    else map_ports().read_map_file(file, [&](Reader& r) { apply(r, nullptr); });
    char sprite[256];
    std::strcpy(sprite, picture_name());
    if (char* const dot = std::strrchr(sprite, '.')) *dot = 0;
    std::strcat(sprite, ".spr");
    host().destroy(ground().get());
    ground() = load_ground(*library(), sprite);
    changed() = 1;
}
void Map::destroy() {
    for (int32_t i = 0; i < cell_count(); ++i) {
        CellState* const s = cell(i)->state.get();
        if (!s) continue;
        drop_animations(s->ground);
        drop_animations(s->object);
    }
    host().release(states().get());
    host().release(cells().get());
    host().release(unused_50().get());
    host().release(unused_54().get());
    host().release(ghost().get());                          // its state stays behind
    host().release(pointed_at().get());
    const auto destroy = [](Object* o) { host().destroy(o); };
    destroy(picture().get());
    destroy(ground().get());
    destroy(floor().get());
    for (const Graph g : {Graph::Footpaths, Graph::Roads}) if (nodes(g)) host().release(nodes(g).get());
    library()->maps().remove_item(address_of(this));
    host().destroy_section(path_section());
    destroy(canvas().get());
    for (NumberList* const l : {entrances().get(), exits().get(), kitchen().get()}) if (l) host().release(l);
    changed_parts().destroy();
    stations().destroy();
}
void Map::load(Reader& in) {
    in.get<int32_t>();                                       // version
    const bool names = in.get<int32_t>() == 0;
    for (int32_t* const f : {&cell_width(), &cell_height(), &shown_columns(), &shown_rows(), &columns(), &rows(), &view_x(), &view_y()}) in.get(*f);
    wanted_view_x() = view_x();
    wanted_view_y() = view_y();
    for (int32_t* const f : {&view_min_x(), &view_min_y(), &view_max_x(), &view_max_y()}) in.get(*f);
    in.get<std::array<int32_t, 4>>();
    draws_ground() = draws_objects() = 1;
    draws_footpaths() = draws_roads() = 0;
    in.get<int32_t>();
    is_placing() = 0;
    in.get(has_picture());
    in.read(picture_name(), kNameBytes);
    in.get(last_node_id());
    in.get(unused_f0());

    const int32_t count = cell_count();
    cells() = new_objects<Cell>(count);
    ghost() = new_objects<Cell>(1);
    ghost()->state = new_objects<CellState>(1);
    state_count() = count;
    states() = new_objects<CellState>(count);
    unused_50() = unused_54() = nullptr;
    unused_58() = unused_5c() = -1;
    ghost_sprite() = 0;
    link_colour() = 0xffff;
    hides_ghost() = 0;
    figures() = nullptr;
    changed() = 1;
    feet_x() = kWheelsX;
    feet_y() = kWheelsY;
    host().create_section(path_section());
    set_cell_sizes();
    choose_empty_sprites();
    load_nodes(in);
    clear_cells();
    for (int32_t i = 0; i < cell_count();) {
        if (in.get<int32_t>() == kSkip) i += in.get<int32_t>();
        else load_cell(in, *cell(i++)->state, names);
    }

    kitchen() = nullptr;
    if (in.get<int32_t>() == 1) {
        const int32_t numbers = in.get<int32_t>();
        kitchen() = static_cast<NumberList*>(host().allocate(uint32_t(numbers + 1) * sizeof(int32_t)));
        for (int32_t i = 0; i <= numbers; ++i) in.get((&kitchen()->count)[i]);
    }
    if (!has_picture()) picture() = nullptr;
    else if (is_room()) {                                   // the name is that of a picture; there is a sprite beside it
        if (char* const dot = std::strrchr(picture_name(), '.')) *dot = 0;
        std::strcat(picture_name(), ".spr");
        ground() = load_ground(*library(), picture_name());
        floor() = nullptr;
    } else picture() = load_city_picture(*library());
    if (is_room()) find_room_corners();
    else stock_column() = stock_row() = guests_end_column() = kitchen_end_row() = 0;
    entrances() = nullptr;
    exits() = nullptr;
    find_special_places(true, !kitchen(), true);
}
void Map::load_nodes(Reader& r) {
    footpaths() = nullptr;
    roads() = nullptr;
    pointed_at() = new_objects<Node>(1);
    chosen_node() = nullptr;
    r.get(footpath_count());
    r.get(road_count());
    for (const Graph g : {Graph::Footpaths, Graph::Roads}) if (node_count(g) > 0) nodes(g) = new_objects<Node>(node_count(g));
    for (const Graph g : {Graph::Footpaths, Graph::Roads}) for (int32_t i = 0; i < node_count(g); ++i) load_node(r, nodes(g)[i], i);
}
void Map::clear_cells() {
    for (int32_t row = 0, i = 0; row < rows(); ++row)
        for (int32_t column = 0; column < columns(); ++column, ++i) {
            CellState& s = states()[i];
            Cell& c = *cell(i);
            c = {((rows() - row) * cell_width() >> 1) + column * (cell_width() >> 1), (cell_height() * row >> 1) + column * (cell_height() >> 1), &s};
            s.number = i;
            s.ground = s.object = {kNoSprite, 0, nullptr};
            s.marks = -1;
            s.figures = nullptr;
            s.node = -1;                                    // the two bytes behind it are not set
            s.walkable = 0;
            std::ranges::fill(s.flags, uint8_t(0));
            s.cars = -1;
            s.people = s.claimed = 0;
        }
}
void Map::load_cell(Reader& r, CellState& s, bool names) {
    r.get(s.number);
    r.get(s.node);
    r.get(s.cars);
    r.get(s.people);
    r.get(s.claimed);
    s.claimed = s.claimed == 1;
    r.get(s.walkable);
    r.get(s.marks);
    r.get(s.flags);
    for (Layer* const layer : {&s.ground, &s.object}) {
        layer->sprite = load_sprite_index(r, *library(), names);
        load_animations(*layer, layer->sprite);
    }
}
void Map::save(Writer& w) {
    w.put(kVersion);
    w.put(int32_t(1));                                      // without names of sprites
    for (int32_t* const f : {&cell_width(), &cell_height(), &shown_columns(), &shown_rows(), &columns(), &rows(), &view_x(), &view_y(),
                             &view_min_x(), &view_min_y(), &view_max_x(), &view_max_y()}) w.put(*f);
    w.write(&draws_ground(), 4 * sizeof(int32_t));
    w.put(is_placing());
    w.put(has_picture());
    w.write(picture_name(), kNameBytes);
    w.put(last_node_id());
    w.put(unused_f0());
    w.put(footpath_count());
    w.put(road_count());
    for (const Graph g : {Graph::Footpaths, Graph::Roads}) for (int32_t i = 0; i < node_count(g); ++i) save_node(w, nodes(g)[i]);
    for (int32_t i = 0; i < cell_count();) {
        const auto empty = [&](const CellState* s) { return !s || (s->ground.sprite == kNoSprite && s->object.sprite == kNoSprite && s->cars == -1); };
        int32_t skipped = 0;
        while (i + skipped < cell_count() && empty(cell(i + skipped)->state.get())) ++skipped;
        if (skipped) {
            w.put(kSkip);
            w.put(skipped);
            i += skipped;
            continue;
        }
        const CellState& s = *cell(i++)->state;
        w.put(kCell);
        w.put(s.number);
        w.put(s.node);
        w.put(s.cars);
        w.put(s.people);
        w.put(s.claimed);
        w.put(s.walkable);
        w.put(s.marks);
        w.put(s.flags);
        w.put(s.ground.sprite);
        w.put(s.object.sprite);
    }
    w.put(int32_t(kitchen() ? 1 : 0));
    if (!kitchen()) return;
    w.put(kitchen()->count);
    w.write(kitchen().get(), uint32_t(kitchen()->count + 1) * sizeof(int32_t));
}

// ---- figures -------------------------------------------------------------------------------------------------
void Map::save_figure(Writer& w, Figure& f) {
    AnimationSet& set = *f.animations();
    int32_t x = 0, y = 0;
    set.position(f.animation(), x, y);
    w.put(uint8_t(f.moves()));
    w.put(x);
    w.put(y);
    const AnimationSet::Position target = set.target(f.animation());
    w.put(whole(target.x));
    w.put(whole(target.y));
    w.put(f.bubble());
    w.put(f.second_bubble());
    w.put(f.sequence());
    w.put(f.flags());
    w.put(int32_t(f.path_position()));
    for (int32_t* const v : {&f.first_sequence(), &f.cell(), &f.next_cell(), &f.awaited_cell(), &f.awaited_next_cell(), &f.waiting_side(), &f.claimed_cell(),
                             &f.claimed_next_cell(), &f.times_waited(), &f.blocked_cell(), &f.blocked_next_cell()}) w.put(*v);
    w.put(f.path().count);
    for (int32_t i = 0; i < f.path().count; ++i) w.put(f.path().at(i)->id);
    for (const Node* const n : {f.node().get(), f.previous_node().get()}) {
        w.put(int32_t(n != nullptr));
        if (n) w.put(n->id);
    }
}
void Map::load_figure(Reader& r, Figure& figure) {
    AnimationSet& set = *figure.animations();
    const uint8_t moves = r.get<uint8_t>();
    const int32_t x = r.get<int32_t>(), y = r.get<int32_t>();
    set.set_position(figure.animation(), x, y);
    const int32_t target_x = r.get<int32_t>(), target_y = r.get<int32_t>();
    set.set_target(figure.animation(), target_x, target_y);
    r.get(figure.bubble());
    r.get(figure.second_bubble());
    r.get(figure.sequence());
    r.get(figure.flags());
    figure.path_position() = int16_t(r.get<int32_t>());
    for (int32_t* const v : {&figure.first_sequence(), &figure.cell(), &figure.next_cell(), &figure.awaited_cell(), &figure.awaited_next_cell(),
        &figure.waiting_side()}) r.get(*v);
    const bool two_claims = map_ports().save_version() >= kFirstVersionWithTwoClaims;
    const auto get_claims = [&](int32_t& here, int32_t& next) {
        if (two_claims) r.get(here);
        else here = -1;
        r.get(next);
    };
    get_claims(figure.claimed_cell(), figure.claimed_next_cell());
    r.get(figure.times_waited());
    get_claims(figure.blocked_cell(), figure.blocked_next_cell());
    figure.drawn() = Figure::kDrawnNowhere;                   // nowhere
    const Graph graph = figure.is_car() ? Graph::Roads : Graph::Footpaths;
    const auto get_node = [&] { return node_with_id(graph, r.get<uint16_t>()); };
    const int32_t steps = r.get<int32_t>();
    figure.path().clear();
    for (int32_t i = 0; i < steps; ++i) figure.path().add(get_node());
    figure.node() = r.get<int32_t>() ? get_node() : nullptr;
    figure.previous_node() = r.get<int32_t>() ? get_node() : nullptr;
    set.restart_clock(figure.animation());
    if (moves) set.start(figure.animation(), figure.sequence());
}
} // namespace pc2::sim
