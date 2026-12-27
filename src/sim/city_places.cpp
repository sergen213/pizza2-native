#include <cstdio>
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/items.h"
#include "sim/restaurant.h"
#include "sim/texts.h"

namespace pc2::sim {
namespace {
// The list is sorted by these: public buildings first, then company by company.
constexpr uint32_t kEachCompany = 10'000, kHeadquartersPlace = 10'100, kStorePlace = 18'000, kSitePlace = 19'000;
constexpr int32_t kStore = 608, kSite = 618;                                    // phrases: a warehouse, a building site
} // namespace

void City::list_places(List& to) {
    const int32_t own = game().own_player_company();
    for (Building* b : items<Building>(buildings())) {
        const auto add = [&](const char* text, uint32_t colour, uint32_t place) {
            auto& e = *static_cast<ListEntry*>(host().allocate(sizeof(ListEntry)));
            e.create(text, address_of(b), colour);
            e.place = place;
            to.add(&e);
        };
        Company* const c = game().company_or_none(b->company());
        const uint32_t colour = c ? c->colour() : 0, first = uint32_t(b->company()) * kEachCompany;
        char text[256];
        switch (b->type()) {
        case BuildingType::Administration: case BuildingType::Stadium: case BuildingType::Jail:
            if (b->door() != -1)
                add(phrases::kBuildings[int32_t(b->type())], 0, b->type() == BuildingType::Jail ? 2 : b->type() == BuildingType::Stadium ? 1 : 0);
            break;
        case BuildingType::Restaurant: case BuildingType::Headquarters: {
            Restaurant* const r = game().restaurant(b->company(), b->premises());
            const uint32_t place = first + kHeadquartersPlace + (b->type() == BuildingType::Restaurant ? uint32_t(b->premises()) & 0x7f : 0);
            add(r ? r->name() : phrases::kBuildings[int32_t(b->type())], colour, place);
            break;
        }
        case BuildingType::Warehouse: { // only the player's own
            if (b->company() != own) break;
            Warehouse* store = nullptr;
            for (Warehouse* w : items<Warehouse>(c->warehouses())) if (w->building() == Ptr(b)) { store = w; break; }
            if (!store) break;
            std::snprintf(text, sizeof text, "%s: %s", texts()[kStore], store->name());
            add(text, colour, first + kStorePlace);
            break;
        }
        case BuildingType::BuildingSite: // the headquarters of everybody, and what the player himself has ordered
            if (b->next_type() == BuildingType::Headquarters) {
                std::snprintf(text, sizeof text, "%s (%s)", phrases::kBuildings[int32_t(BuildingType::Headquarters)], texts()[kSite]);
                add(text, colour, first + kHeadquartersPlace);
            } else if (b->company() == own) {
                std::snprintf(text, sizeof text, "%s (%s)", texts()[kSite], phrases::kBuildings[int32_t(b->next_type())]);
                add(text, colour, first + kSitePlace);
            }
            break;
        default: break;
        }
    }
}
} // namespace pc2::sim
