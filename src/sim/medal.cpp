// A medal of a restaurant or recipe.
#include "sim/medal.h"
#include "sim/game.h"
#include "sim/host.h"

namespace pc2::sim {
void Medal::create() {
    vtable = host().vtable(Class::Medal);
    year = uint16_t(game().clock().year);
}
void Medal::create(Reader& r) {
    vtable = host().vtable(Class::Medal);
    load(r);
}
void Medal::destroy() { vtable = host().vtable(Class::Medal); }
void Medal::load(Reader& r) { r.get(kind); r.get(year); }
void Medal::save(Writer& w) { w.put(kind); w.put(year); }
} // namespace pc2::sim
