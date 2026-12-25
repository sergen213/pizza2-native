// What lies under the mouse in the restaurant that is shown.
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
bool can_be_picked(Person& p) {
    if (p.is_dead()) return false;
    constexpr Role kUnused29{0x29}, kUnused2a{0x2a};       // nothing is known that creates them
    if (p.is(kUnused29) || p.is(kUnused2a)) return false;
    switch (p.role()) {
    case Role::Policeman: case Role::Cleaner: case Role::Exterminator:
    case Role::Graffiti: case Role::Graffiti2: case Role::StinkBomb: case Role::Explosion: case Role::Bomb: return false;
    case Role::Cook: case Role::Manager: case Role::Waiter: case Role::ErrandBoy: return game().staff().at<Employee>(p.employee())->company() != -1;
    case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier: return p.hired_by() != -1;
    default: return true;
    }
}
void add(List& hits, Hit::Kind kind, Object* what) {
    Hit* const hit = static_cast<Hit*>(host().allocate(sizeof(Hit)));
    hit->kind = kind;
    hit->what = what;
    hits.add(hit);
}
// Where a person is drawn, in the view.
Box box_of(Person& p, Map& map) {
    AnimationSet& set = *p.figure()->animations();
    const int i = p.figure()->animation();
    int x = 0, y = 0, dx, dy;
    set.any_position(i, x, y);
    set.frame_corner(i, dx, dy);
    const auto frame = set.frame_box(i);
    x += dx - map.view_x();
    y += dy - map.view_y();
    return {x, y, x + frame.width, y + frame.height};
}
Sprite* sprite_of(Furniture& f, Map& map) { return map_ports().library().sprite(map.cell(f.tile())->state->object.sprite); }
int cell_under(Person& p, Map& map) {
    int x = 0, y = 0;
    p.figure()->animations()->position(p.figure()->animation(), x, y);
    return map.cell_at(x + Map::kWheelsX, y + Map::kWheelsY, Map::From::Map)->state->number;
}
} // namespace

void Restaurant::pick_people(List* hits, int x, int y) {
    const Locked lock(game().drawing_lock());
    for (int i = 0; i < building()->visitors().count; ++i) {
        Person& p = *person(i);
        if (can_be_picked(p) && p.figure() && box_of(p, *map()).contains(x, y)) add(*hits, Hit::PersonHit, &p);
    }
}
void Restaurant::pick_furniture(List* hits, int x, int y) {
    Box box{1, 1, 0, 0}; // a piece without a picture takes the place of the one before it
    for (int i = 0; i < furniture().count; ++i) {
        Furniture* const f = furniture().at<Furniture>(i);
        if (!f) continue;
        if (Sprite* const sprite = sprite_of(*f, *map())) {
            const Point corner = map()->place_in_view(*map()->cell(f->tile()), *sprite), inside = sprite->position();
            const Size size = sprite->picture();
            box = {corner.x + inside.x, corner.y + inside.y, corner.x + inside.x + size.width, corner.y + inside.y + size.height};
        }
        if (box.contains(x, y)) add(*hits, Hit::FurnitureHit, f);
    }
}
// The one that stands nearest to the viewer. Furniture has to be hit exactly, people only roughly.
Hit* Restaurant::pick(int x, int y) {
    Hit& picked = restaurant_ports().picked();
    picked.kind = Hit::Nothing;
    picked.what = nullptr;
    List* const hits = static_cast<List*>(host().allocate(sizeof(List)));
    hits->create(0);
    pick_people(hits, x, y);
    pick_furniture(hits, x, y);
    int front = -1;
    for (int i = 0; i < hits->count; ++i) {
        const Hit& hit = *hits->at<Hit>(i);
        int tile = -1;
        if (hit.kind == Hit::PersonHit) {
            const Locked lock(game().drawing_lock());
            if (Person& p = static_cast<Person&>(*hit.what); p.figure()) tile = cell_under(p, *map());
        } else if (hit.kind == Hit::FurnitureHit) {
            Furniture& f = static_cast<Furniture&>(*hit.what);
            if (Sprite* const sprite = sprite_of(f, *map())) {
                const Point corner = map()->place_in_view(*map()->cell(f.tile()), *sprite);
                if (sprite->pixel(sprite->pixels(), x - corner.x, y - corner.y, 0)) tile = f.tile();
            }
        }
        if (tile <= front) continue;
        front = tile;
        picked = hit;
    }
    for (int i = 0; i < hits->count; ++i) host().release(hits->at<void>(i));
    delete_list(hits);
    return &picked;
}
} // namespace pc2::sim
