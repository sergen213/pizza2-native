// What the player clicked in the view of a city.
#include "sim/city.h"
#include "sim/drawing_ports.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/new_list.h"
#include "sim/sprite_library.h"

namespace pc2::sim {
namespace {
Point on_map(Map& m, Point in_view) {
    const int32_t zoom = drawing_ports().zoom();
    return {(in_view.x << zoom) + m.view_x(), (in_view.y << zoom) + m.view_y()};
}
void add(List& to, ClickTarget::Kind kind, Object* object) {
    auto* const t = static_cast<ClickTarget*>(host().allocate(sizeof(ClickTarget)));
    t->kind = kind;
    t->object = object;
    to.add(t);
}
// People whose windows the player can open.
bool can_be_clicked(Person& p) {
    switch (p.role()) {
    case Role::Policeman: case Role::Exterminator: case Role::FlyerBoy: case Role::Cleaner: case Role::Explosion: return false;
    case Role::Cook: case Role::Waiter: case Role::ErrandBoy: case Role::Manager:
        return game().staff().at<Employee>(p.employee())->company() != Employee::kNobody;
    default: return true;
    }
}
} // namespace

void City::people_at(List& found, Point in_view) {
    constexpr int32_t kWidth = 20;                      // people are narrower than their pictures
    const Locked lock(game().drawing_lock());
    const Point at = {in_view.x << drawing_ports().zoom(), in_view.y << drawing_ports().zoom()};
    for (Person* p : items<Person>(game().people())) {
        if (p->city() != number() || !p->figure() || p->figure()->flags() & 1 || !can_be_clicked(*p)) continue;
        Figure& f = *p->figure();
        AnimationSet& set = *f.animations();
        Point place{}, corner{};
        set.position(f.animation(), place.x, place.y);
        set.frame_corner(f.animation(), corner.x, corner.y);
        const int32_t left = place.x + corner.x - map()->view_x(), top = place.y + corner.y - map()->view_y();
        if (at.x >= left && at.x <= left + kWidth && at.y >= top && at.y <= top + set.frame_box(f.animation()).height) add(found, ClickTarget::Person, p);
    }
}
void City::buildings_at(List& found, Point in_view) {
    const Point at = on_map(*map(), in_view);
    for (Building* b : items<Building>(buildings())) {
        if (!b || b->type() == BuildingType::UndergroundStation || b->station() == Building::kNoTarget) continue;
        const Rect& r = b->area();
        if (at.x >= r.left && at.x <= r.right && at.y >= r.top && at.y <= r.bottom) add(found, ClickTarget::Building, b);
    }
}
ClickTarget City::target_at(Point in_view) {
    const WorkList candidates(new_list());
    people_at(*candidates, in_view);
    buildings_at(*candidates, in_view);
    // Of several the one that is farthest in front, by the number of its cell. People come before buildings.
    int32_t person_cell = -1, building_cell = -1;
    ClickTarget person{}, building{};
    for (ClickTarget* t : items<ClickTarget>(*candidates)) {
        if (t->kind == ClickTarget::Person) {
            const Locked lock(game().drawing_lock());
            Figure* const f = static_cast<Person*>(t->object.get())->figure().get();
            if (!f) continue;
            Point feet{};
            f->animations()->any_position(f->animation(), feet.x, feet.y);
            const int32_t cell = map()->cell_at(feet.x + Map::kWheelsX, feet.y + Map::kWheelsY, Map::From::Map)->state->number;
            if (cell > person_cell) {
                person = *t;
                person_cell = cell;
            }
        } else {
            const Locked lock(game().map_lock());
            Building& b = static_cast<Building&>(*t->object);
            const Point on = on_map(*map(), in_view), at = {on.x - b.area().left, on.y - b.area().top};
            if (Sprite* const s = map()->library()->sprite(b.sprite())) {
                s->load();
                if (s->pixel(s->data().get(), at.x, at.y, nullptr) && b.place() > building_cell) {
                    building = *t;
                    building_cell = b.place();
                }
            }
            // Its animations belong to it as well. The original does not ask here whether another building is farther in front.
            const Layer& object = map()->cell(b.place())->state->object;
            for (int32_t i = 0; i < object.animation_count; ++i) {
                const CellAnimation& a = object.animations[i];
                if (a.kind->runs_always == SpriteAnimation::kSometimes || !a.kind->set->covers(a.animation, at.x, at.y)) continue;
                building = *t;
                building_cell = b.place();
            }
        }
    }
    for (ClickTarget* t : items<ClickTarget>(*candidates)) host().release(t);
    return person_cell != -1 ? person : building;
}
} // namespace pc2::sim
