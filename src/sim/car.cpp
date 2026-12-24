#include "sim/car.h"
#include <algorithm>
#include "sim/city.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/lock.h"

namespace pc2::sim {
namespace {
CarPorts* g_ports = nullptr;
constexpr int32_t kWheelsX = 160, kWheelsY = 208;       // in the picture
}
void set_car_ports(CarPorts& p) { g_ports = &p; }

void Car::create(City& c) {
    vtable() = host().vtable(Class::Car);
    map() = c.map();
    model() = int32_t(random().in_range(0, kModels - 1));
    create_figure();
}
void Car::create_figure() {
    constexpr int32_t kNodes = 60;
    auto& f = *static_cast<Figure*>(host().allocate(Figure::kBytes));
    f.path() = {static_cast<Ptr<Node>*>(host().allocate(kNodes * sizeof(Ptr<Node>))), 0, kNodes};
    figure() = &f;
    f.animations() = g_ports->pictures(model());
    if (f.animations()) f.animation() = g_ports->add_animation(*f.animations());
    AnimationSet* const light = g_ports->lights(model());
    lights() = light ? g_ports->add_animation(*light) : kNone;
    f.person() = Figure::kCar;
    f.field_08() = f.field_0a() = 0xffff;
    f.next_on_cell() = f.next() = nullptr;
    f.path_position() = Figure::kNoPath;
    f.sequence() = f.first_sequence() = 0;
    f.field_10() = 0;
    f.node() = f.previous_node() = nullptr;
    std::fill_n(f.cells(), Figure::kCells, kNone);
    g_ports->add_figure(*map(), f);
    f.drawn() = {0xffff, 0xffff, -1, -1};
    f.field_74() = 0;
    f.car() = this;
}
void Car::destroy() {
    vtable() = host().vtable(Class::Car);
    Figure* const f = figure().get();
    if (f->animations()) g_ports->remove_animation(*f->animations(), f->animation());
    if (f->path().nodes) host().release(f->path().nodes.get());
    host().release(f);
    if (lights() != kNone) g_ports->remove_animation(*g_ports->lights(model()), lights());
}
void Car::save(Writer& w) {
    w.put(g_ports->number_of(*map()));
    w.put(model());
    g_ports->save_figure(*map(), w, *figure());
}
void Car::load(Reader& r) {
    vtable() = host().vtable(Class::Car);
    map() = g_ports->map(r.get<int32_t>());
    r.get(model());
    create_figure();
    g_ports->load_figure(*map(), r, *figure());
}
uint8_t Car::moves() { return figure() ? g_ports->animation_runs(*figure()->animations(), figure()->animation()) : 0; }

void Car::put_at(Node& n) {
    g_ports->move_animation(*figure()->animations(), figure()->animation(), n.x - kWheelsX, n.y - kWheelsY);
    figure()->node() = &n;
}
void Car::put_somewhere() {
    Node* n;
    do n = g_ports->random_road_node(*map()); while (!g_ports->is_free_road(*map(), *n));
    g_ports->claim_road(*map(), *n, *figure());
    put_at(*n);
}
void Car::move_somewhere() {
    forget_picture();
    Figure& f = *figure();
    if (f.path_position() != Figure::kNoPath) {
        g_ports->stop_animation(*f.animations(), f.animation());
        f.path().count = 0;
        f.path_position() = Figure::kNoPath;
    }
    put_somewhere();
}
// Has the place redrawn where the car was. The rectangle stays in the coordinates of the screen; the next drawing replaces it.
void Car::forget_picture() {
    const Locked figures(game().map_lock());
    if (!figure()) return;
    Rect& r = figure()->drawn();
    r = {r.left - map()->view_x(), r.top - map()->view_y(), r.right - map()->view_x(), r.bottom - map()->view_y()};
    g_ports->redraw_screen(r);
}
void Car::drive(Node& from, Node& to) {
    g_ports->find_way(*map(), *figure(), from, to);
    g_ports->start(*map(), *figure());
}
void Car::drive_somewhere() {
    Node& from = *figure()->node();
    drive(from, *g_ports->random_road_node(*map()));
}
} // namespace pc2::sim
