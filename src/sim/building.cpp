// A house of the town: what it is, who may enter, its sign and its influence on advertising.
#include "sim/building.h"
#include <algorithm>
#include "sim/building_entrances.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/host.h"
#include "sim/influence.h"
#include "sim/lock.h"
#include "sim/map_ports.h"
#include "sim/map_view.h"
#include "sim/person.h"

namespace pc2::sim {
namespace {
constexpr int32_t kNone = -1;

// The order of the file. The city follows, then the lists.
template <class Visit> void visit_saved(Building& b, Visit visit) {
    visit(&b.type(), 4); visit(&b.company(), 4); visit(&b.for_rent(), 4); visit(&b.for_sale(), 4); visit(&b.premises(), 4);
    visit(&b.next_type(), 4); visit(&b.next_sprite(), 4); visit(&b.hours_of_work(), 4); visit(&b.station(), 4); visit(&b.price(), 4);
    visit(&b.destroyed(), 4); visit(&b.area(), sizeof(Rect)); visit(&b.sprite(), 4); visit(&b.place(), 4);
    visit(&b.entrance_x(), 8); visit(&b.facing(), 4); visit(&b.door(), 4); visit(&b.city(), 4);
}
void save_list(Writer& w, const List& list) {
    w.put(list.count);
    for (int32_t i = 0; i < list.count; ++i) w.put(list.find(i));
}
void load_list(Reader& r, List& list) {
    for (int32_t left = r.get<int32_t>(); left > 0; --left) list.add(r.get<uint32_t>());
}
Rect grown(const Rect& r) { constexpr int32_t kBy = 50; return {r.left - kBy, r.top - kBy, r.right + kBy, r.bottom + kBy}; }
Rect moved(const Rect& r, int32_t x, int32_t y) { return {r.left + x, r.top + y, r.right + x, r.bottom + y}; }
} // namespace

void Building::create() {
    vtable() = host().vtable(Class::Building);
    more_doors().create(0);
    visitors().create(0);
    type() = next_type() = BuildingType::Any;
    company() = sprite() = place() = city() = door() = premises() = facing() = station() = next_sprite() = kNone;
    area() = {};
    for_rent() = for_sale() = hours_of_work() = entrance_x() = entrance_y() = price() = destroyed() = 0;
    influence() = nullptr;
}
void Building::load(Reader& r) {
    vtable() = host().vtable(Class::Building);
    more_doors().create(0);
    visitors().create(0);
    visit_saved(*this, [&](void* v, uint32_t bytes) { r.read(v, bytes); });
    r.get<int32_t>();                                       // the map, which the city knows
    load_list(r, more_doors());
    influence() = r.get<int32_t>() == 1 ? static_cast<Influence*>(host().allocate(Influence::kBytes))->load(r) : nullptr;
    load_list(r, visitors());
}
void Building::save(Writer& w) {
    visit_saved(*this, [&](const void* v, uint32_t bytes) { w.write(v, bytes); });
    w.put(map_ports().library().maps().id_of(address_of(home()->map().get())));
    save_list(w, more_doors());
    w.put(int32_t(bool(influence())));
    if (influence()) influence()->save(w);
    save_list(w, visitors());
}
void Building::destroy() {
    vtable() = host().vtable(Class::Building);
    if (type() == BuildingType::Poster && influence()) { // that of a restaurant belongs to somebody else
        host().release(influence().get());
        influence() = nullptr;
    }
    visitors().destroy();
    more_doors().destroy();
}
void Building::create_influence(int32_t size_class) { influence() = static_cast<Influence*>(host().allocate(Influence::kBytes))->create_unowned(size_class); }

// ---- place and picture ---------------------------------------------------------------------------------------------------
City* Building::home() { return game().city(city()); }
int32_t Building::x() {
    Map* const m = home()->map().get();
    return m ? middle(*m).x : kNone;
}
int32_t Building::y() {
    Map* const m = home()->map().get();
    return m ? middle(*m).y : kNone;
}
void Building::set_area(Map& m, Cell& c) {
    Size size;
    const Point at = m.place_in_view(c, *m.largest_sprite(c, size));
    area() = moved({at.x, at.y, at.x + size.width, at.y + size.height}, m.view_x(), m.view_y());
}
void Building::update_lights(Map& m) { m.show_lights(place(), visitors().count > 0 ? 2 : 1); }
void Building::set_door(Node& n) {
    door() = n.index;
    n.kind = type() == BuildingType::UndergroundStation ? Node::kStation : Node::kAddress;
}
Node* Building::any_door() {
    Map& m = *home()->map();
    const int32_t doors = more_doors().count;
    return m.node(Graph::Footpaths, doors == 0 ? door() : int32_t(more_doors().find(int32_t(random().in_range(0, uint32_t(doors - 1))))));
}
void Building::show() {
    Map* const m = home()->map().get();
    if (!m) return;
    const Point corner = m->corner_of_view({x(), y()});
    move_view(game(), *m, corner.x, corner.y);
}
void Building::set_sprite(int32_t s) {
    sprite() = s;
    const auto all = entrances();
    const auto e = std::ranges::find(all, s, &Entrance::sprite);
    if (e == all.end()) return;
    entrance_x() = e->x;
    entrance_y() = e->y;
    facing() = e->facing;
}
void Building::change_to(BuildingType new_type, int32_t new_sprite) {
    Map* const m = home()->map().get();
    if (!m) return;
    const auto show_sign = [&](bool on) {
        if (Company* const c = game().company_or_none(company())) game().city(game().current_city())->show_signs(on, *this, *c);
    };
    if (type() == BuildingType::Restaurant && new_type != BuildingType::Restaurant) show_sign(false);
    hide_signs(*m, kAllSigns);
    sprite() = new_sprite;
    type() = new_type;
    {
        const Locked figures(game().figures_lock());
        Cell& c = *cell(*m);
        Layer& picture = c.state->object;
        drop_animations(picture);
        const Rect old = moved(grown(m->object_area(c)), m->view_x(), m->view_y());
        picture.sprite = new_sprite;
        m->redraw_ground(old);
        m->load_animations(picture, new_sprite);
        if (type() == BuildingType::Restaurant) show_sign(true);
        set_area(*m, c);
    }
    show_on_small_map();
}
bool Building::is_inside_city() {
    constexpr int32_t kTolerance = 35;
    Map* const m = game().city(game().current_city())->map().get();
    Sprite* const s = m ? m->library()->sprite(sprite()) : nullptr;
    if (!s) return false;
    const Point corner = m->place_in_view(*cell(*m), *s), start = s->position();
    const Size size = s->picture();
    const Rect painted = moved({start.x, start.y, start.x + size.width, start.y + size.height}, corner.x + m->view_x(), corner.y + m->view_y());
    const Rect part = m->visible_part();
    return painted.left >= part.left - kTolerance && painted.right <= part.right + kTolerance && painted.top >= part.top - kTolerance
        && painted.bottom <= part.bottom + kTolerance;
}

// ---- owner and price -----------------------------------------------------------------------------------------------------
void Building::set_owner(Map& m, int32_t new_company) {
    company() = new_company;
    m.show_colour(place(), uint8_t(new_company == kNone ? 0 : game().company_or_none(new_company)->colour_index() + 1));
}
void Building::set_price() {
    if (!is_inside_city()) return;
    const auto sell_for = [&](int32_t amount) { for_sale() = 1; price() = amount; };
    switch (type()) {
    case BuildingType::Residence: case BuildingType::OtherResidence: case BuildingType::Ruin: return sell_for(1'000);
    case BuildingType::Pub: return sell_for(7'000);
    case BuildingType::Office: return sell_for(10'000);
    case BuildingType::Hotel: return sell_for(20'000);
    case BuildingType::Factory: return sell_for(25'000);
    case BuildingType::DepartmentStore: return sell_for(30'000);
    case BuildingType::Cinema: return sell_for(35'000);
    case BuildingType::University: return sell_for(40'000);
    case BuildingType::School: return sell_for(45'000);
    case BuildingType::Bank: return sell_for(50'000);
    case BuildingType::Opera: return sell_for(60'000);
    case BuildingType::EmptyRestaurant: case BuildingType::EmptyRestaurant2: case BuildingType::EmptyRestaurant3:
    case BuildingType::EmptyWarehouse: case BuildingType::EmptyWarehouse2: case BuildingType::EmptyWarehouse3: for_rent() = 1; return;
    default: return;
    }
}
bool Building::can_be_bought() { return type() == BuildingType::Ruin || (for_sale() && home()->count(type()) > 1); }

namespace {
constexpr int32_t kSizes = 3, kHeadquartersSizes = 4, kHeadquartersGroups = 6; // the last three look different, but have one size
bool in_group(int32_t sprite, int32_t first, int32_t sizes) { return sprite >= first && sprite < building_sprite::of_size(first, sizes); }
} // namespace
bool Building::looks_like_empty_restaurant() { return in_group(sprite(), building_sprite::kEmptyRestaurant, kSizes); }
bool Building::looks_like_empty_warehouse() { return in_group(sprite(), building_sprite::kEmptyWarehouse, kSizes); }
int32_t Building::size_by_sprite() {
    using namespace building_sprite;
    if (in_group(sprite(), kHeadquarters, kHeadquartersGroups)) return std::min((sprite() - kHeadquarters) / kDirections, kHeadquartersSizes - 1);
    for (const int32_t first : {kWarehouse, kEmptyWarehouse, kEmptyRestaurant, kRestaurant}) if (in_group(sprite(), first, kSizes))
        return (sprite() - first) / kDirections;
    return kNone;
}

// ---- people inside --------------------------------------------------------------------------------------------------------
void Building::enter(Person& p) {
    if (visitors().id_of(uint32_t(p.id())) != kNone) return;
    visitors().add(uint32_t(p.id()));
    p.listed_in() = this;
    if (visitors().count == 1) update_lights(*home()->map());
}
bool Building::strike_off(Person& p) {
    const bool was_here = visitors().remove_item(uint32_t(p.id()));
    p.listed_in() = nullptr;
    return was_here;
}
bool Building::leave(Person& p, bool keeps_place) {
    const bool was_here = strike_off(p);
    if (!keeps_place) p.building() = nullptr;
    if (visitors().count == 0) update_lights(*home()->map());
    return was_here;
}
Person* Building::visitor(int32_t position) { return game().people().at<Person>(int32_t(visitors().find(position))); }
Person* Building::visitor_with(Role r) {
    for (int32_t i = 0; i < visitors().count; ++i) if (Person* const p = visitor(i); p->role() == r) return p;
    return nullptr;
}
int32_t Building::count_visitors(Role r) {
    int32_t n = 0;
    for (int32_t i = 0; i < visitors().count; ++i) if (Person* const p = visitor(i); p && !p->is_dead() && p->role() == r) ++n;
    return n;
}
void Building::evict() {
    replace_in_plans(game(), *this);
    for (int32_t i = visitors().count - 1; i >= 0; --i) {
        Person& p = *visitor(i);
        if (p.bubble() == Bubble::OnThePhone) {
            p.searching() = p.found() = 0;
            p.set_bubble(Bubble::None);
            p.start_countdown(Countdown::UntilHungry);
        }
        if (p.building().get() != this) leave(p, true);
        else {
            Building* const next = p.plan(game().clock().hour / 3).get();
            p.go_to(*next, Errand::FollowPlan);
            p.aim() = next;
        }
    }
    send_visitors_away(game(), *this);
}

int32_t Building::advertising_radius() { return influence() ? influence()->radius() : -1; }

// ---- signs ------------------------------------------------------------------------------------------------------------------
void Building::show_signs(Map& m, int32_t signs) {
    const Locked figures(game().figures_lock());
    Cell& c = *cell(m);
    if (c.state->marks == kNone) c.state->marks = 0;
    c.state->marks |= signs;
    if (signs == kPhone) c.state->flags[0] = 0;
    m.draw_marks(c, Map::Task::Collect);
}
void Building::hide_signs(Map& m, int32_t signs) {
    const Locked figures(game().figures_lock());
    Cell& c = *cell(m);
    if (c.state->marks == kNone) return;
    c.state->marks &= ~signs;
    if (c.state->marks == 0) c.state->marks = kNone;
    m.draw_marks(c, Map::Task::Collect);
}
bool Building::has_signs(Map& m, int32_t signs) { return cell(m)->state->marks & signs; }     // without any, the marks have all bits
void Building::set_phone_progress(Map& m, uint8_t step) {
    cell(m)->state->flags[0] = step;
    m.draw_marks(*cell(m), Map::Task::Collect);
}
} // namespace pc2::sim
