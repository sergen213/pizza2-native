// What lies under the mouse in the restaurant that is shown.
#include "sim/restaurant_internal.h"

namespace pc2::sim {
namespace {
bool can_be_picked(Person& p) {
    if (p.is_outside()) return false;
    switch (p.kind()) {
    case Person::Police: case Person::Cleaner: case Person::Exterminator: case 0x29: case 0x2a:
    case Person::Killer1: case Person::Killer2: case Person::Bomber: case Person::Demolisher: case Person::Saboteur: return false;
    case Person::CookKind: case Person::ManagerKind: case Person::WaiterKind: case Person::HelperKind: return game().employees().at<Employee>(p.employee())->company() != -1;
    case Person::Guard: case Person::Gangster1: case Person::Gangster2: case Person::Gangster3: return p.hired_by() != -1;
    }
    return true;
}
void add(List& hits, Hit::Kind kind, Object* what) {
    Hit* const hit = static_cast<Hit*>(host().allocate(sizeof(Hit)));
    hit->kind = kind;
    hit->what = what;
    hits.add(hit);
}
} // namespace

void Restaurant::pick_people(List* hits, int x, int y) {
    const Locked lock(game().sprite_lock());
    for (int i = 0; i < building()->people().count; ++i) {
        Person& p = *person(i);
        if (can_be_picked(p) && p.sprite() && ports().box_of(p, *map()).contains(x, y)) add(*hits, Hit::PersonHit, &p);
    }
}
void Restaurant::pick_furniture(List* hits, int x, int y) {
    Box box{1, 1, 0, 0}; // a piece without a picture takes the place of the one before it
    for (int i = 0; i < furniture().count; ++i) {
        Furniture* const f = furniture().at<Furniture>(i);
        if (!f) continue;
        ports().box_of(*f, *map(), box);
        if (box.contains(x, y)) add(*hits, Hit::FurnitureHit, f);
    }
}
// The one that stands nearest to the viewer. Furniture has to be hit exactly, people only roughly.
Hit* Restaurant::pick(int x, int y) {
    Hit& picked = ports().picked();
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
            const Locked lock(game().sprite_lock());
            if (Person& p = static_cast<Person&>(*hit.what); p.sprite()) tile = ports().tile_under(p, *map());
        } else if (hit.kind == Hit::FurnitureHit) {
            if (Furniture& f = static_cast<Furniture&>(*hit.what); ports().is_on_picture(f, *map(), x, y)) tile = f.tile();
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
