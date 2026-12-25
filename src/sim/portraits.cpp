#include "sim/portraits.h"
#include <algorithm>
#include <cstdio>
#include "sim/employee.h"

namespace pc2::sim {
namespace {
PortraitPorts* g_ports = nullptr;
constexpr const char* kNames[] = {"HAARE", "AUGEN", "MUND", "HEAD"};
constexpr Portraits::Part kOrder[] = {Portraits::Head, Portraits::Mouth, Portraits::Eyes, Portraits::Hair};     // from the back
constexpr Portraits::Part kLoaded[] = {Portraits::Head, Portraits::Eyes, Portraits::Hair, Portraits::Mouth};
} // namespace
void set_portrait_ports(PortraitPorts& p) { g_ports = &p; }

void Portraits::create() {
    for (const Part p : kLoaded) for (const bool woman : {false, true}) pictures(p, woman).create(0);
    for (const Part p : kLoaded) {
        for (const bool woman : {true, false}) {
            for (int number = 0;; ++number) {
                char file[64];
                std::snprintf(file, sizeof file, "PizzaImages\\%s_%c_%02d.spr", kNames[p], woman ? 'F' : 'M', number);
                const uint32_t sprite = g_ports->load_sprite(file);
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
        for (int32_t i = 0, n = all.live; i < n; ++i) if (const uint32_t sprite = all.find(i)) g_ports->delete_sprite(sprite);
        all.clear();
    }
    for (const Part p : {Mouth, Hair, Eyes, Head}) for (const bool woman : {true, false}) pictures(p, woman).destroy();
}
void Portraits::draw(uint32_t surface, bool woman, const int32_t (&numbers)[kParts]) {
    for (const Part p : kOrder) if (const uint32_t sprite = pictures(p, woman).find(numbers[p])) g_ports->draw(sprite, surface);
}
bool Portraits::show(uint32_t window, int32_t id, bool woman, const int32_t (&numbers)[kParts]) {
    const PortraitPorts::Element e = g_ports->element(window, id);
    if (!e.found) return false;
    const uint32_t surface = g_ports->create_surface();
    uint32_t sprite = e.sprite;
    if (e.shared) {                                                     // the element gets a sprite of its own
        int32_t width = 0, height = 0, x = 0, y = 0;
        g_ports->size(sprite, width, height);
        g_ports->place(window, id, x, y);
        sprite = g_ports->create_sprite(width, height);
        g_ports->remove_element(window, id);
        g_ports->add_element(window, id, x, y, sprite);
    }
    g_ports->aim(surface, g_ports->pixels(sprite));
    draw(surface, woman, numbers);
    g_ports->redraw(window, id);
    g_ports->delete_surface(surface);
    return true;
}
bool Portraits::show(uint32_t window, int32_t id, Employee& e) {
    return show(window, id, e.look() != 0, {e.portrait(Hair), e.portrait(Eyes), e.portrait(Mouth), e.portrait(Head)});
}
} // namespace pc2::sim
