// Photos of people.
#include "sim/portraits.h"
#include <algorithm>
#include <cstdio>
#include "sim/drawing_ports.h"
#include "sim/employee.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/person.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
PortraitPorts* g_ports = nullptr;
bool g_guards_have_faces = false;
constexpr const char* kNames[] = {"HAARE", "AUGEN", "MUND", "HEAD"};
constexpr Portraits::Part kOrder[] = {Portraits::Head, Portraits::Mouth, Portraits::Eyes, Portraits::Hair};     // from the back
constexpr Portraits::Part kLoaded[] = {Portraits::Head, Portraits::Eyes, Portraits::Hair, Portraits::Mouth};
} // namespace
void set_portrait_ports(PortraitPorts& p) { g_ports = &p; }
int32_t portrait_count(int part) { return g_ports->count(part); }
void let_guards_have_faces(bool yes) { g_guards_have_faces = yes; }
bool guards_have_faces() { return g_guards_have_faces; }

void Portraits::create(Surface& display, Archives& archives) {
    for (const Part p : kLoaded) for (const bool woman : {false, true}) pictures(p, woman).create(0);
    for (const Part p : kLoaded) {
        for (const bool woman : {true, false}) {
            for (int number = 0;; ++number) {
                char file[64];
                std::snprintf(file, sizeof file, "PizzaImages\\%s_%c_%02d.spr", kNames[p], woman ? 'F' : 'M', number);
                Sprite* const sprite = new_sprite(display, archives, file);
                if (!sprite) break;
                pictures(p, woman).add(sprite);
            }
        }
        g_ports->count(p) = std::min(pictures(p, true).live, pictures(p, false).live);
    }
}
void Portraits::destroy() {
    for (const Part p : kLoaded) for (const bool woman : {true, false}) {
        List& all = pictures(p, woman);
        for (int32_t i = 0, n = all.live; i < n; ++i) if (auto* const sprite = all.at<Object>(i)) host().destroy(sprite);
        all.clear();
    }
    for (const Part p : {Mouth, Hair, Eyes, Head}) for (const bool woman : {true, false}) pictures(p, woman).destroy();
}
void Portraits::draw(Surface& surface, bool woman, const int32_t (&numbers)[kParts]) {
    for (const Part p : kOrder) if (auto* const sprite = pictures(p, woman).at<Sprite>(numbers[p])) sprite->draw(surface, 0, 0);
}
bool Portraits::show(uint32_t window, int32_t id, bool woman, const int32_t (&numbers)[kParts]) {
    gui::Window& w = *from_address<gui::Window>(window);
    const gui::PictureRef* const picture = w.picture(id);
    if (!picture) return false;
    Surface& surface = *drawing_ports().display_surface().new_child();
    Sprite* sprite = picture->sprite.get();
    if (picture->name[0]) {                                             // other elements use this sprite as well: this one gets its own
        const Size size = sprite->picture();
        int32_t x = 0, y = 0;
        gui::ports().position(w, id, x, y);
        sprite = new_sprite(size.width, size.height);
        w.remove(id);
        w.add_sprite(id, x, y, sprite, true);
    }
    surface.aim_at(reinterpret_cast<uint16_t*>(sprite->pixels()), uint16_t(sprite->row_bytes() >> 1), uint16_t(sprite->rows()), sprite->row_bytes(), false);
    draw(surface, woman, numbers);
    Rect area{};
    gui::ports().area_of(w, id, area);
    w.redraw(area, true);
    host().destroy(&surface);
    return true;
}
bool Portraits::show(uint32_t window, int32_t id, Employee& e) {
    return show(window, id, e.look() != 0, {e.portrait(Hair), e.portrait(Eyes), e.portrait(Mouth), e.portrait(Head)});
}
bool Portraits::show_guard(uint32_t window, int32_t id, Person& p) {
    // From his number, which a saved game keeps. Not from the random numbers of the game: they would go on differently.
    uint32_t mixed = uint32_t(p.id()) * 0x9e3779b1u;
    mixed = (mixed ^ mixed >> 15) * 0x85ebca6bu;
    mixed ^= mixed >> 13;
    int32_t numbers[kParts];
    for (int part = 0; part < kParts; ++part) {
        const auto count = uint32_t(std::max(portrait_count(part), 1));
        numbers[part] = int32_t(mixed % count);
        mixed /= count;
    }
    return show(window, id, !p.is_man(), numbers);
}
} // namespace pc2::sim
