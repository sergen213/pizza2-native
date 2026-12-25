// The lists that a city keeps for all its buildings together: who is in them, and how far away its posters are.
#include <cmath>
#include "sim/building.h"
#include "sim/city.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/person.h"

namespace pc2::sim {
void City::strike_off(Person& p) {
    for (int32_t i = 0, n = buildings().count; i < n; ++i) buildings().at<Building>(i)->strike_off(p);
}
void City::list_visitors() {
    for (int32_t i = 0, n = buildings().count; i < n; ++i) {
        Building& b = *buildings().at<Building>(i);
        for (int32_t v = b.visitors().count - 1; v >= 0; --v) {
            if (Person* const p = b.visitor(v)) p->listed_in() = &b;
            else b.visitors().remove(v);
        }
    }
}
List* City::posters_from(Building& from) {
    auto* const all = static_cast<List*>(host().allocate(sizeof(List)));
    all->create(0);
    const Point here = from.middle(*map());
    for (int32_t i = 0, n = buildings().count; i < n; ++i) {
        Building& b = *buildings().at<Building>(i);
        if (b.type() != BuildingType::Poster) continue;
        const Point there = b.middle(*map());
        const int32_t dx = (here.x - there.x) >> 1, dy = here.y - there.y;     // the map is drawn at an angle: twice as wide as high
        auto* const d = static_cast<PosterDistance*>(host().allocate(sizeof(PosterDistance)));
        d->position = i;
        d->distance = int32_t(std::sqrt(double(dx * dx + dy * dy)));
        all->add(d);
    }
    return all;
}
} // namespace pc2::sim
