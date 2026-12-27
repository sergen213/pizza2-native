// Where guests spend their day.
#include <array>
#include "sim/host.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
using enum BuildingType;
constexpr int kPlaces = 8, kGroups = 8;
struct DayPlan {
    std::array<BuildingType, kPlaces> places;
    std::array<std::array<uint8_t, kPlaces>, Person::kTimeZones> percent; // for every time zone, beginning at midnight
};
constexpr DayPlan kPlans[kGroups] = {
    {{Residence, School, Pavilion, DepartmentStore, Playground, OtherResidence, Cinema, Church}, // kids
     {{{100}, {100}, {0, 100}, {0, 100}, {20, 10, 25, 10, 20, 10, 0, 5}, {5, 0, 30, 10, 20, 10, 20, 5}, {60, 0, 10, 0, 0, 20, 10, 0}, {100}}}},
    {{Residence, School, DepartmentStore, Cinema, Pub, Pavilion, OtherResidence, Bank}, // teens
     {{{90, 0, 0, 5, 5}, {100}, {0, 100}, {0, 100}, {10, 40, 20, 0, 0, 20, 5, 5}, {0, 10, 30, 10, 5, 40, 5, 0}, {0, 0, 0, 30, 45, 20, 5, 0},
     {20, 0, 0, 30, 30, 10, 10, 0}}}
     },
    {{Residence, University, DepartmentStore, Pub, Cinema, Office, SpecialBuilding, Pavilion}, // students
     {{{50, 0, 0, 40, 10}, {100}, {50, 40, 0, 0, 0, 10}, {0, 80, 10, 0, 0, 10}, {0, 40, 20, 10, 0, 5, 5, 20}, {0, 30, 10, 5, 20, 5, 10, 20},
     {0, 10, 0, 30, 30, 0, 10, 20}, {0, 5, 0, 50, 30, 0, 0, 15}}}
     },
    {{Residence, Factory, DepartmentStore, Cinema, Pub, Pavilion, OtherResidence, Church}, // louts
     {{{90, 0, 0, 0, 5, 0, 5}, {100}, {0, 100}, {0, 100}, {30, 0, 30, 0, 20, 10, 0, 10}, {0, 100}, {20, 0, 0, 20, 30, 20, 10, 0}, {40, 0, 0, 20, 30, 0, 10, 0}}}
     },
    {{Residence, Office, DepartmentStore, Cinema, Pub, Pavilion, Bank, Opera}, // yuppies
     {{{60, 0, 0, 10, 30}, {100}, {0, 100}, {0, 100}, {0, 40, 20, 0, 10, 20, 10, 0}, {0, 70, 20, 0, 0, 0, 10, 0}, {0, 10, 0, 20, 20, 20, 0, 30},
     {20, 0, 0, 10, 40, 0, 0, 30}}}
     },
    {{Residence, Office, DepartmentStore, Cinema, Pub, Bank, Factory, Opera}, // big shots
     {{{50, 0, 0, 0, 50}, {100}, {60, 20, 0, 0, 0, 0, 20}, {0, 10, 40, 0, 0, 40, 10, 0}, {0, 10, 40, 0, 20, 20, 10, 0}, {0, 10, 50, 0, 30, 0, 10, 0},
     {0, 0, 0, 10, 20, 0, 0, 70}, {0, 0, 0, 10, 40, 0, 0, 50}}}
     },
    {{Residence, Bank, Church, DepartmentStore, Cinema, SpecialBuilding, Pavilion, Pub}, // gothics
     {{{100}, {100}, {100}, {0, 20, 40, 20, 0, 0, 20, 0}, {10, 0, 30, 20, 0, 20, 20, 0}, {0, 10, 20, 20, 20, 10, 20, 0}, {20, 0, 20, 0, 20, 10, 10, 20},
     {80, 0, 0, 0, 0, 0, 0, 20}}}
     },
    {{Hotel, SpecialBuilding, DepartmentStore, Church, Opera, Bank, Pavilion, Pub}, // tourists
     {{{40, 0, 0, 0, 0, 0, 0, 60}, {100}, {100}, {0, 20, 30, 20, 0, 10, 20, 0}, {0, 25, 20, 15, 0, 10, 20, 10}, {0, 25, 20, 15, 0, 0, 20, 20},
     {0, 15, 0, 20, 20, 0, 25, 20}, {0, 0, 0, 0, 25, 0, 20, 55}}}
     },
};

// Who works in a factory may also work at the docks where a city has them.
std::array<BuildingType, kPlaces> places_in(City& city, const DayPlan& plan) {
    constexpr int32_t kPercentAtFactories = 50;
    auto places = plan.places;
    if (city.count(Dock) > 0 && city.random_building(Dock, nullptr, false))
        for (BuildingType& p : places)
            if (p == Factory && random().in_range(1, 100) > kPercentAtFactories) p = Dock;
    return places;
}
} // namespace

void Person::make_plan(int kind) {
    if (kind == -1) kind = int(role());
    constexpr int kOldLout = 0x15; // an unused role with the plan of a lout
    if (kind == kOldLout) kind = int(Role::Lout);
    if (kind >= 0 && kind < kGroups) {
        const DayPlan& p = kPlans[kind];
        const auto places = places_in(game().played_city(), p);
        for (int i = 1; i <= kTimeZones; ++i) {
            const int zone = i % kTimeZones;
            int dice = int(random().in_range(0, 99)), k = 0;
            while (dice >= p.percent[size_t(zone)][size_t(k)]) dice -= p.percent[size_t(zone)][size_t(k++)];
            if (places[size_t(k)] == Residence) { plan(zone) = home(); continue; }
            City& c = *game().cities().at<City>(city());
            Building* b = c.random_building(places[size_t(k)], nullptr, false);
            plan(zone) = b ? b : c.random_building(Residence, nullptr, false);
        }
        return;
    }
    const auto live_at = [&](BuildingType t) { move_home(int(t), nullptr); };
    switch (Role(kind)) {
    case Role::Official: case Role::JobSeeker: case Role::Mayor: case Role::Unused19: case Role::Exterminator: return live_at(Administration);
    case Role::FatMan: return live_at(Hotel);
    case Role::Supplier: return live_at(BuildingType::Supplier);
    case Role::Policeman: return live_at(Police);
    case Role::Punk: case Role::Guard: case Role::Gangster: case Role::Thug: case Role::Courier: return live_at(Jail);
    default: return live_at(Residence);
    }
}
} // namespace pc2::sim
