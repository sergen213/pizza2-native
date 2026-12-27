// Cars in the streets.
#include "sim/car.h"
#include "sim/city.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"
#include "sim/map_ports.h"

namespace pc2::sim {
namespace {
constexpr int32_t kCarPictures = 2;                     // kind of figures in the library; the lights follow the models
SpriteLibrary& library() { return map_ports().library(); }
}
AnimationSet* Car::light_set() { return library().people(kCarPictures, kModels + model()).get(); }

void Car::create(City& c) {
    vtable() = host().vtable(Class::Car);
    map() = c.map();
    model() = int32_t(random().in_range(0, kModels - 1));
    create_figure();
}
void Car::create_figure() {
    auto& f = *static_cast<Figure*>(host().allocate(Figure::kBytes));
    f.path().create();
    figure() = &f;
    f.animations() = library().people(kCarPictures, model());
    if (f.animations()) f.animation() = f.animations()->add(kNone);
    AnimationSet* const light = light_set();
    lights() = light ? light->add(kNone) : kNone;
    f.person() = Figure::kCar;
    f.bubble() = f.second_bubble() = -1;
    f.next_on_cell() = f.next() = nullptr;
    f.path_position() = Figure::kNoPath;
    f.sequence() = f.first_sequence() = 0;
    f.flags() = 0;
    f.node() = f.previous_node() = nullptr;
    for (int32_t* const number : {&f.cell(), &f.next_cell(), &f.awaited_cell(), &f.awaited_next_cell(), &f.waiting_side(), &f.claimed_cell(),
        &f.claimed_next_cell(), &f.blocked_cell(),
                                  &f.blocked_next_cell(), &f.times_waited()}) *number = kNone;
    map()->add_figure(f);
    f.drawn() = Figure::kDrawnNowhere;
    f.owner() = nullptr;
    f.car() = this;
}
void Car::destroy() {
    vtable() = host().vtable(Class::Car);
    Figure* const f = figure().get();
    if (f->animations()) f->animations()->remove(f->animation());
    f->path().destroy();
    host().release(f);
    if (lights() != kNone) light_set()->remove(lights());
}
void Car::save(Writer& w) {
    w.put(library().maps().id_of(address_of(map().get())));
    w.put(model());
    map()->save_figure(w, *figure());
}
void Car::load(Reader& r) {
    vtable() = host().vtable(Class::Car);
    auto number = r.get<int32_t>();
    library().maps().to_position(number);
    map() = library().maps().at<Map>(number);
    r.get(model());
    create_figure();
    map()->load_figure(r, *figure());
}

void Car::put_at(Node& n) {
    figure()->animations()->set_position(figure()->animation(), n.x - Map::kWheelsX, n.y - Map::kWheelsY);
    figure()->node() = &n;
}
void Car::put_somewhere() {
    Node* n;
    do n = map()->random_node(Graph::Roads); while (!map()->car_can_start(*n));
    map()->claim_start(*n, *figure());
    put_at(*n);
}
void Car::move_somewhere() {
    forget_picture();
    Figure& f = *figure();
    if (f.path_position() != Figure::kNoPath) {
        f.stop();
        f.path().clear();
        f.path_position() = Figure::kNoPath;
    }
    put_somewhere();
}
// Has the place redrawn where the car was. The rectangle stays in the coordinates of the screen; the next drawing replaces it.
void Car::forget_picture() {
    const Locked figures(game().figures_lock());
    if (!figure()) return;
    Rect& r = figure()->drawn();
    r = {r.left - map()->view_x(), r.top - map()->view_y(), r.right - map()->view_x(), r.bottom - map()->view_y()};
    map_ports().changed_area().add(r);
}
void Car::drive(Node& from, Node& to) {
    map()->plan_path(Graph::Roads, *figure(), from, to);
    map()->move_figure(*figure(), map_ports().game_ms());
}
void Car::drive_somewhere() {
    Node& from = *figure()->node();
    drive(from, *map()->random_node(Graph::Roads));
}
} // namespace pc2::sim
