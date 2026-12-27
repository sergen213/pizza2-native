// How far the good name of a restaurant and its advertising reach.
#include "sim/influence.h"
#include <algorithm>
#include <cmath>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/missions.h"
#include "sim/player.h"
#include "sim/rounding.h"

namespace pc2::sim {
Influence* Influence::create(int32_t size_class, int32_t owner) {
    vtable() = host().vtable(Class::Influence);
    set_size(size_class);
    advertising() = 0;
    medals() = 0;
    advertised() = 0;
    company() = owner;
    return this;
}
Influence* Influence::create_unowned(int32_t size_class) { return create(size_class, -1); }
Influence* Influence::load(Reader& in) {
    vtable() = host().vtable(Class::Influence);
    read(in);
    return this;
}
void Influence::read(Reader& in) {
    in.read(&company(), 4);
    in.read(&base(), 4);
    in.read(&advertising(), 8);
    in.read(&medals(), 4);
    in.read(&advertised(), 1);
}
void Influence::save(Writer& out) {
    out.put(company());
    out.put(base());
    out.put(advertising());
    out.put(medals());
    out.put(advertised());
}
static constexpr int32_t kSmallest = 120, kLeast = 60, kMost = 500;        // radius
void Influence::set_size(int32_t size_class) { base() = size_class >= 0 && size_class <= 2 ? kSmallest + 20 * size_class : 0; }

int32_t Influence::radius() {
    int32_t v = int32_t(int64_t(advertising())) + medals() + base();
    if (company() == game().own_player_company()) {
        if (game().missions().larger_influence()) v = half_as_much_again(v);
        else if (game().missions().small_influence()) v = kSmallest;
    }
    if (company() != -1) {
        const int32_t attraction = std::max(100 - (100 - game().played_city().official_favour()[company()]) / 3, 0);
        const int32_t reduced = int32_t(int64_t(std::sqrt(attraction * 0.01) * v));
        v = reduced * (100 + 3 * game().company_or_none(company())->leader()->talent(Talent::Salesperson)) / 100;
    }
    return base() > 0 && v < kLeast ? kLeast : std::min(v, kMost);
}
void Influence::push(double step, double limit) {
    double& now = advertising();
    if (limit == 0 || (limit > 0 ? limit <= now : limit >= now)) return;
    now += step;
    if (limit > 0 ? now > limit : now < limit) now = limit;
    advertised() = 1;
}
void Influence::fade() {
    double& now = advertising();
    if (!advertised()) {
        if (now > 0) now = std::max(now - 4, 0.0);
        else if (now < 0) now = std::min(now + 2, 0.0);
    }
    advertised() = 0;
    count_medals();
}
void Influence::count_medals() {
    constexpr int32_t kPoints[] = {30, 40, 20};             // by kind of medal; shared out over its age in years
    medals() = 0;
    for (Medal* m : items<Medal>(game().company_or_none(company())->leader()->medals())) {
        const int32_t age = game().clock().year - m->year + 1;
        if (age > 0 && age < 4 && int32_t(m->kind) >= 0 && int32_t(m->kind) < 3) medals() += kPoints[int32_t(m->kind)] / age;
    }
}
} // namespace pc2::sim
