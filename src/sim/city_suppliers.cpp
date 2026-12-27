// The suppliers of ingredients.
#include <algorithm>
#include <cstring>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/game_people.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/lock.h"
#include "sim/new_list.h"
#include "sim/texts.h"

namespace pc2::sim {
void City::create_suppliers() {
    // From the cheapest grade to the best. Everything varies a little; only freshness and quality become worse by it.
    struct Grade { int32_t freshness, quality; float rise, price; };
    static constexpr Grade kGrades[] = {{350, 20, 0.02f, 0.3f}, {500, 40, 0.05f, 0.45f}, {650, 60, 0.1f, 0.6f}, {800, 80, 0.15f, 0.75f},
        {1000, 100, 0.18f, 0.95f}};
    const WorkList places(buildings_of(BuildingType::Supplier, nullptr, false));
    Supplier* s = suppliers();
    for (Building* b : items<Building>(*places)) {
        const int32_t grade = (b->sprite() - building_sprite::kSupplier) >> 2;
        const Grade& usual = kGrades[grade];
        Random dice = random();
        s->freshness = usual.freshness - 70 + int32_t(dice.in_range(0, 70));
        s->quality = usual.quality - 7 + int32_t(dice.in_range(0, 7));
        s->rise_per_warehouse = float((int32_t(dice.in_range(0, 15)) - 15) * double(0.001f) + usual.rise);
        s->price = float(int32_t(dice.in_range(0, 5)) * double(0.01f) + usual.price);
        s->place = b->place();
        std::ranges::fill(s->delivered_today, 0);
        std::ranges::fill(s->delivered_yesterday, 0);
        std::strcpy(s->name, phrases::kSupplierNames[int32_t(dice.in_range(0, 2)) + grade * 3]);
        ++s;
    }
}
Supplier* City::supplier(int32_t index) { return index < 0 ? nullptr : suppliers() + index; }
int32_t City::index_of(const Supplier* s) {
    int32_t i = 0;
    while (i < kSuppliers - 1 && suppliers() + i != s) ++i;
    return i;
}

void City::send_suppliers(Warehouse& w, Building& from) {
    Building* const warehouse = w.building().get();
    const Locked figures(game().figures_lock()), drawing(game().drawing_lock());
    for (int32_t i = 0; i < w.level() + 1; ++i) {
        Person& p = new_person(Role::Supplier, number());
        std::strcat(std::strcpy(p.name(), "Sup "), w.name());
        add_person(game(), p);
        p.appear_at(from, true);
        p.home() = &from;
        p.counter() = int32_t(random().in_range(4, 7)) * i + 1; // one after the other
        p.set_state(State::Unloading);
        p.assignment() = warehouse;
        p.set_gait(Person::kLoadedGait);
        p.set_job(Job::DeliverStock);
    }
}
bool uses_supplier(int32_t supplier, int32_t company) {
    for (Warehouse* w : items<Warehouse>(game().company_or_none(company)->warehouses())) if (w->supplier() == supplier) return true;
    return false;
}
void collect_customers(List& to, int32_t supplier) {
    to.clear();
    for (int i = 0; i < kCompanies; ++i)
        if (Company* const c = game().company_or_none(i))
            for (Warehouse* w : items<Warehouse>(c->warehouses())) if (w->supplier() == supplier) to.add(w);
}
} // namespace pc2::sim
