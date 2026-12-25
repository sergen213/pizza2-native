#include "installed.h"
#include <algorithm>
#include <cstring>
#include <map>
#include "port/port.h"
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/ingredient.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/settings.h"

// The daily life of a city (the original's functions from 0x4d7000 to 0x4dcfff), as installed.
using namespace pc2;
using namespace pc2::live;
using guest::ref;
using guest::to_guest;
using sim::items;
namespace {
sim::City& city() { return *sim::game().city(sim::game().current_city()); }
guest::addr city_at() { return to_guest(&city()); }
uint32_t at_city(guest::addr function, std::initializer_list<uint32_t> args = {}) { return guest::thiscall(function, city_at(), args); }

void add(Hash& h, uint32_t v) { h.add(v); }
void add_all(Hash& h, const void* p, size_t bytes) { h.add_bytes(p, bytes); }

// A copy of the game consists of the calling thread only. If another thread is in the middle of a step at that moment, the copy
// waits for its locks and flags for ever. The threads that draw and that play for the computer mark a step in two flags of the
// game, which they only set under its lock: while this holds the lock and both are 0, no step runs and none begins.
struct NoStep {
    sim::Lock& lock = *ref<sim::Ptr<sim::Lock>>(Game::object() + 0x23c);
    NoStep() {
        for (;; Game::pause(1)) {
            lock.enter();
            if (!ref<int32_t>(Game::object() + 0x24c) && !ref<int32_t>(Game::object() + 0x250)) break;
            lock.leave();
        }
    }
    ~NoStep() { lock.leave(); }
    NoStep(const NoStep&) = delete;
};

// All native functions of the city and of what it calls. The time stands still for them too.
StillPorts& still_ports() { static StillPorts ports; return ports; }
void install() {
    port::install_map();
    port::install_restaurant();
    port::install_recipes();
    port::install_city();
    sim::set_map_ports(still_ports());
}

// Both copies run the calls; the results and the whole memory have to be equal. The same calls must also do something:
// an empty function in place of the native ones has to be noticed.
void same(const char* what, const std::function<uint32_t()>& calls) {
    static const Installed native(install);
    // First what the original's comparison functions use while it sorts. Then how often the locks of the lists and of the heap were
    // taken: to rate a menu the original makes and deletes some lists twice.
    CompareOptions options{.ignore = {{0x57df98, 20}, {0x57dfb8, 4}, {0x57dfc0, 28}, {0x579b04, 8}, {0x585798, 8}}, .timeout_ms = 60'000};
    // Buffers of native map functions; the original has these on its stack. The readers of files use those of the game itself.
    for (const port::MapPorts* p : {static_cast<const port::MapPorts*>(&still_ports()), static_cast<const port::MapPorts*>(&port::map_ports())}) {
        options.ignore.emplace_back(p->scratch(), p->kScratchBytes);
        options.ignore.emplace_back(p->stream_buffer(), 1u << 16);
    }
    const NoStep now;                               // before the other locks: a step may need them to come to its end
    const Comparison c = native.compare(calls, options);
    EXPECT_TRUE(c) << what << ": " << c;
    const Comparison nothing = compare(calls, [] { return 0u; }, options);
    EXPECT_EQ(nothing.outcome, Comparison::Outcome::Different) << what << " has no effect: " << nothing;
}
template <class F> void for_seeds(uint32_t count, F f) { for (uint32_t s = 1; s <= count; ++s) { seed(s * 7919); f(); } }

class CityLifeCompare : public Compare, public testing::WithParamInterface<const char*> {
protected:
    void SetUp() override {
        Compare::SetUp();
        if (!IsSkipped() && !HasFatalFailure()) load(GetParam());
    }
};
std::string name_of(const testing::TestParamInfo<const char*>& i) {
    std::string s(i.param, std::strlen(i.param) - 4);
    std::ranges::replace(s, '-', '_');
    return s;
}
INSTANTIATE_TEST_SUITE_P(Saves, CityLifeCompare, testing::Values("third-quarter.piz", "one-restaurant.piz", "campaign-london.piz"), name_of);

std::vector<sim::Building*> with_door() {
    std::vector<sim::Building*> v;
    for (sim::Building* b : items<sim::Building>(city().buildings())) if (b->door() != -1 && b->facing() != -1) v.push_back(b);
    return v;
}
std::vector<sim::Restaurant*> all_restaurants() {
    std::vector<sim::Restaurant*> v;
    for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) for (auto* r : items<sim::Restaurant>(c->restaurants())) v.push_back(r);
    return v;
}
} // namespace

TEST_P(CityLifeCompare, Buildings) {
    on_guest([] {
        const auto& list = city().buildings();
        const auto building = [&](int i) { return list.find(i % list.count); };
        same("random building", [&] {
            Hash h;
            for_seeds(6, [&] { for (int type = -1; type < 0x25; ++type) for (uint32_t sale : {0u, 1u, 0xff00u}) add(h, at_city(0x4d74c0, {uint32_t(type), building(type + 40), sale})); });
            return h.value();
        });
        same("search", [&] {
            Hash h;
            for (int i = 0; i < list.count; ++i) {
                const uint32_t b = building(i);
                const uint32_t id = at_city(0x4d75b0, {b});
                add(h, id);
                add(h, at_city(0x4d7e90, {b}));
                add(h, at_city(0x4d75d0, {id}));
                add(h, at_city(0x4d75d0, {uint32_t(i)}));
                add(h, at_city(0x4d7600, {uint32_t(guest::ptr<sim::Building>(b)->place())}));
            }
            for (uint32_t odd : {0u, 77u}) for (guest::addr f : {0x4d75b0u, 0x4d7e90u}) add(h, at_city(f, {odd}));
            for (uint32_t odd : {uint32_t(-1), 99'999u, 100'000u, 200'000u}) { add(h, at_city(0x4d75d0, {odd})); add(h, at_city(0x4d7600, {odd})); }
            for (int type = -1; type < 0x25; ++type) add(h, at_city(0x4d8780, {uint32_t(type)}));
            return h.value();
        });
        const auto doors = with_door();
        same("nearest department store", [&] {
            Hash h;
            for (size_t i = 0; i < doors.size(); i += 5) add(h, at_city(0x4d8be0, {to_guest(doors[i])}));
            return h.value();
        });
        const guest::addr counts = guest::alloc(256);
        same("guests of the neighbourhood", [&] {
            Hash h;
            for (size_t i = 0; i < doors.size(); i += 9) {
                add(h, at_city(0x4d7d60, {to_guest(doors[i]), counts}));
                add_all(h, guest::ptr(counts), 256);
                for (uint32_t radius : {0u, 10u, 150u, 600u}) add(h, at_city(0x4d8320, {to_guest(doors[i]), radius}));
            }
            return h.value();
        });
        same("buildings near", [&] {
            Hash h;
            const uint32_t map = city().map().value;
            for (size_t i = 0; i < doors.size(); i += 23) {
                const uint32_t node = to_guest(city().map()->node(sim::Graph::Footpaths, doors[i]->door()));
                for (int type : {-1, 0, 7, 8, 0x0f, 0x14, 0x20})
                    for (uint32_t radius : {0u, 60u, 180u, 1000u})
                        for (uint32_t sale : {0u, 1u}) add(h, ref<uint32_t>(at_city(0x4d8470, {map, uint32_t(type), node, radius, sale}) + 0x14)); // the lists stay and are compared
            }
            return h.value();
        });
        same("advertised restaurants", [&] {
            Hash h;
            // Every restaurant is asked for from its own place and from others; some lists are empty.
            for (uint32_t group = 0; group < 8; ++group)
                for (size_t i = 0; i < doors.size(); i += 7) {
                    const auto& node = *city().map()->node(sim::Graph::Footpaths, doors[i]->door());
                    const uint32_t found = at_city(0x4d7ed0, {group, uint32_t(node.x), uint32_t(node.y)});
                    add(h, ref<uint32_t>(found + 0x14));
                    if (ref<uint32_t>(found + 0x14))
                        for (int p = 0; p < sim::game().people().count; p += 11) add(h, at_city(0x4d82b0, {sim::game().people().find(p), found}));
                }
            return h.value();
        });
        same("best restaurants", [&] {
            Hash h;
            for (int group = -1; group < 8; ++group) add(h, at_city(0x4d8140, {uint32_t(group)}));
            add(h, at_city(0x4d8220));
            return h.value();
        });
        same("missing types", [&] {
            Hash h;
            for_seeds(60, [&] { add(h, at_city(0x4da880, {0})); add(h, at_city(0x4da880, {1})); });
            // As if the city had plenty of everything.
            for (int i = 0; i < list.count; ++i) if (i % 3) guest::ptr<sim::Building>(building(i))->type() = sim::BuildingType(i % 0x22);
            for_seeds(60, [&] { add(h, at_city(0x4da880, {0})); add(h, at_city(0x4da880, {1})); });
            return h.value();
        });
    });
}

TEST_P(CityLifeCompare, BuildingWork) {
    on_guest([] {
        const auto doors = with_door();
        std::map<sim::BuildingType, sim::Building*> of_type;
        for (sim::Building* b : doors) of_type.emplace(b->type(), b);
        for (int work = 1; work <= 7; ++work)
            same(("start work " + std::to_string(work)).c_str(), [&] {
                Hash h;
                for (const auto& [type, b] : of_type)
                    for (uint32_t company : {0u, 1u}) {
                        const uint32_t next = work == 6 && company ? 0x11 : work == 5 ? 8 : 0x23;
                        if (work == 6 && company && city().police_stations() > 3) continue; // there is room for five
                        add(h, at_city(0x4d77b0, {to_guest(b), uint32_t(work), work >= 5 ? uint32_t(-1) : company, next, work >= 5 ? 0x88c : company ? uint32_t(-1) : 0x8a0}));
                    }
                return h.value();
            });
        same("rebuild and set owner", [&] {
            seed(5);
            for (size_t i = 0; i + 1 < doors.size(); i += 12) {
                at_city(0x4dc9a0, {to_guest(doors[i]), uint32_t(i % 15)});
                at_city(0x4dc720, {to_guest(doors[i + 1]), i % 2 ? uint32_t(-1) : 0});
            }
            return 0u;
        });
        for (uint32_t better : {0u, 1u})
            same("develop", [&] {
                for_seeds(4, [&] { for (int company : {-1, 0, 1}) at_city(0x4daaf0, {uint32_t(company), better}); });
                return 0u;
            });
        same("move guests", [&] { for_seeds(3, [&] { at_city(0x4dcd00); }); return 0u; });
        // The headquarters level and others count here, but no window is open.
        same("finish work", [&] {
            seed(11);
            size_t i = 3;
            for (int32_t type : {8, 0, 0x0f, 0x10, 0x11, 0x1c, 0x1c, 0x23}) {
                for (uint32_t company : {0u, 1u}) {
                    sim::Building& b = *doors[i += 3];
                    b.company() = int32_t(company);
                    b.hours_of_work() = 1;
                    b.next_type() = sim::BuildingType(type);
                    b.next_sprite() = type == 0x0f ? 0x858 : type == 0x10 ? 0x834 : type == 0x11 ? 0x975 : type == 0x1c ? 0x81c : 0x88c;
                }
            }
            at_city(0x4d8d50, {1});
            return 0u;
        });
        same("extensions", [&] {
            seed(12);
            for (sim::Restaurant* r : all_restaurants()) {
                r->building()->hours_of_work() = 1;
                r->building()->next_type() = sim::BuildingType::Restaurant;
                r->building()->next_sprite() = r->building()->sprite() + 4;
                r->size() = 2;
            }
            for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) for (auto* w : items<sim::Warehouse>(c->warehouses())) {
                w->building()->hours_of_work() = 1;
                w->building()->next_type() = sim::BuildingType::Warehouse;
                w->building()->next_sprite() = 0x83c;
                w->building()->premises() = 100'000;
            }
            at_city(0x4d8d50, {2});
            return 0u;
        });
        same("signs", [&] {
            for (const uint32_t f : {0x4dc420u, 0x4dc540u})
                for (uint32_t on : {1u, 0u, 1u})
                    for (sim::Building* b : items<sim::Building>(city().buildings()))
                        for (uint32_t company : {0u, 1u}) if (auto* c = sim::game().company_or_none(int(company))) at_city(f, {on, to_guest(b), to_guest(c)});
            return 0u;
        });
    });
}

TEST_P(CityLifeCompare, TasteAndSuppliers) {
    on_guest([] {
        const guest::addr out = guest::alloc(16);
        same("appeal of ingredients", [&] {
            Hash h;
            for (uint32_t completely : {0u, 1u})
                for (uint32_t group = 0; group < 8; ++group)
                    for (int i = 0; i < 86; ++i) if (const uint32_t ingredient = to_guest(sim::game().ingredient(i).get())) {
                        add(h, at_city(0x4d7640, {completely, group, ingredient, out, out + 4}));
                        add_all(h, guest::ptr(out), 8);
                    }
            for (uint32_t i = 0; i < 86; ++i) add(h, at_city(0x4db170, {i | 0x1200}));
            for (uint32_t group = 0; group < 8; ++group) {
                for (uint32_t kind = 0; kind < 7; ++kind) add(h, at_city(0x4dbfc0, {group, kind}));
                for (int style = -1; style < 6; ++style) add(h, at_city(0x4dbff0, {group, uint32_t(style)}));
            }
            return h.value();
        });
        same("changes of taste", [&] {
            Hash h;
            at_city(0x4da7c0, {0});
            for_seeds(150, [&] {
                const uint32_t group = sim::random().in_range(0, 7), number = sim::random().in_range(0, 85);
                at_city(0x4da810, {group, number});
                at_city(0x4db260, {group});
                at_city(0x4db1d0, {uint32_t(-1)});
                if (number < 10) at_city(0x4db1d0, {number % 2});
                add(h, at_city(0x4dcb70, {group, number % 4, number}));
                at_city(0x4dcc20);
                add_all(h, &city().file(), sizeof(sim::CityFile));
            });
            std::memset(&city().file().simple_taste, 0, 4 * sizeof(sim::CityFile::ByGroup));
            for_seeds(20, [&] { at_city(0x4dcc20); });
            return h.value();
        });
        same("suppliers", [&] {
            Hash h;
            for_seeds(5, [&] { at_city(0x4d8650); add_all(h, city().suppliers(), 5 * sizeof(sim::Supplier)); });
            const guest::addr list = guest::call(0x54e221, {sizeof(sim::List)});
            guest::thiscall(0x4013a0, list, {0});
            for (int i = -1; i < 6; ++i) {
                const uint32_t supplier = at_city(0x4da630, {uint32_t(i)});
                add(h, supplier);
                add(h, at_city(0x4da690, {supplier}));
                for (uint32_t company : {0u, 1u}) add(h, uint8_t(at_city(0x4da6b0, {uint32_t(i), company})));
                at_city(0x4da650, {list, uint32_t(i)});
                add(h, ref<uint32_t>(list + 0x14));
            }
            return h.value();
        });
        same("delivery", [&] {
            seed(3);
            for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i))
                for (auto* w : items<sim::Warehouse>(c->warehouses())) at_city(0x4dc1a0, {to_guest(w), city().buildings().find(20 + i)});
            return 0u;
        });
    });
}

TEST_P(CityLifeCompare, Authorities) {
    on_guest([] {
        // Donations of all sizes, also equal ones; then rounds of everything that depends on them.
        const auto donate = [](uint32_t round) {
            constexpr uint32_t kAmounts[] = {0, 1, 100, 330, 499, 500, 660, 667, 700, 750, 760, 1000, 4'000'000'000u};
            for (uint32_t i = 0; i < 6; ++i) if (sim::game().company_or_none(int(i))) city().mayor_donations()[i] = kAmounts[(round * (i + 3) + i * i) % std::size(kAmounts)];
        };
        same("mayor", [&] {
            Hash h;
            for (uint32_t gifts : {0u, 3u}) {
                sim::game().player(0)->missions()->mayor_gifts() = int32_t(gifts);
                for (uint32_t round = 0; round < 60; ++round) {
                    donate(round);
                    add(h, at_city(0x4d8090));
                    add(h, at_city(0x4d80e0));
                    at_city(0x4da390);
                    at_city(0x4da200, {round % 2, round * 37});
                    add_all(h, city().mayor_favour(), 24);
                    if (round % 10 == 0) at_city(0x4da300);
                }
            }
            for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) c->field<double>(0x108) = 10; // nobody can pay
            donate(7);
            at_city(0x4da300);
            return h.value();
        });
        same("visits of the mayor", [&] {
            for_seeds(20, [&] {
                donate(sim::random().in_range(0, 50));
                for (auto* p : items<sim::Person>(sim::game().people())) if (p->role() == sim::Role::Mayor) { p->job() = sim::Job::None; p->waits_for_shift() = 1; }
                at_city(0x4da550);
            });
            return 0u;
        });
        same("visits of officials", [&] {
            Hash h;
            for (uint32_t s = 1; s < 60; ++s) {
                for (int i = 0; i < 6; ++i) city().official_favour()[i] = int32_t(s * uint32_t(i + 5) % 101);
                int32_t all = 0;
                for (int i = 0; i < 6; ++i) if (sim::game().company_or_none(i)) { const uint32_t share = at_city(0x4da700, {uint32_t(i)}); add(h, share); all += int32_t(share); add(h, at_city(0x4da760, {uint32_t(i)})); }
                for (auto* p : items<sim::Person>(sim::game().people())) if (p->role() == sim::Role::Official) p->job() = sim::Job::None;
                // One draw in a hundred makes the original read uninitialized memory of its stack.
                seed(s);
                sim::random().next();
                const bool undefined = int32_t(sim::random().in_range(0, uint32_t(all))) == all;
                seed(s);
                if (!undefined) at_city(0x4da110);
            }
            return h.value();
        });
        same("results of inspections", [&] {
            Hash h;
            for (sim::Restaurant* r : all_restaurants())
                for (uint32_t office = 0; office < 3; ++office)
                    for (int order : {-1, 0, 2})
                        for (int client : {-1, 0, 1}) {
                            at_city(0x4d9a10, {office, to_guest(r), uint32_t(order), uint32_t(client)});
                            sim::game().shown_restaurant() = order ? r : nullptr;
                        }
            for (uint32_t event = 0; event < 4; ++event) for (int company = -1; company < 6; ++company) add(h, at_city(0x4dc660, {event, uint32_t(company)}));
            return h.value();
        });
        same("medals", [&] {
            for (int favour : {0, 60, 100}) {
                for (int i = 0; i < 6; ++i) city().mayor_favour()[i] = favour;
                at_city(0x4d9780);
            }
            return 0u;
        });
        same("contest", [&] {
            for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) {
                c->contest_entry() = 0;
                if (!c->contest_recipe() && ref<uint32_t>(to_guest(c) + 0x110 + 0xc)) c->contest_recipe().value = ref<uint32_t>(ref<uint32_t>(to_guest(c) + 0x114));
            }
            seed(9);
            at_city(0x4dce00);
            Hash started;
            add_all(started, &city().contest_group(), 16);
            at_city(0x4dce70);
            return started.value();
        });
    });
}

TEST_P(CityLifeCompare, Police) {
    on_guest([] {
        const auto doors = with_door();
        const guest::addr out = guest::alloc(16);
        const auto found_stations = [&](int count) {
            for (int i = city().police_stations(); i < count; ++i) at_city(0x4d77b0, {to_guest(doors[size_t(20 + i * 13)]), 6, uint32_t(-1), 0x11, 0x975});
        };
        same("strength", [&] {
            Hash h;
            for (int stations : {0, 1, 2, 5}) {
                found_stations(stations);
                for (uint32_t money = 0; money < 90'000; money += 1777) {
                    for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) c->reputation() = int32_t(money / (100 + uint32_t(i) * 77) % 101);
                    city().police_donations()[1] = int32_t(money);
                    ref<uint32_t>(out) = ref<uint32_t>(out + 4) = ref<uint32_t>(out + 8) = 5;
                    add(h, at_city(0x4db030, {out, out + 4, out + 8}));
                    add_all(h, guest::ptr(out), 12);
                }
            }
            for (int attention = 0; attention <= 100; attention += 9) {
                for (int i = 0; i < 6; ++i) city().police_attention()[i] = (attention * (i + 1)) % 101;
                for (uint32_t i = 0; i < 6; ++i) if (sim::game().company_or_none(int(i))) { add(h, at_city(0x4da760, {i})); add(h, at_city(0x4dbf50, {i})); }
            }
            return h.value();
        });
        same("donations", [&] {
            found_stations(4);
            for (uint32_t amount : {0u, 999u, 1000u, 2500u, 3999u, 9000u, 1u}) {
                at_city(0x4db010, {0, amount});
                at_city(0x4db010, {1, amount / 3});
                at_city(0x4da2a0);
            }
            for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) c->field<double>(0x108) = 10;
            at_city(0x4db010, {1, 5000});
            at_city(0x4da2a0);
            return 0u;
        });
        same("stations and their men", [&] {
            seed(6);
            found_stations(3);
            for (int money : {0, 30'000, 7'000}) {
                city().police_donations()[0] = money;
                at_city(0x4dae90, {0});
                at_city(0x4dae90, {to_guest(doors[20])});
                at_city(0x4d9c00, {0x17, to_guest(doors[20]), to_guest(doors[3]), uint32_t(money / 7'000)});
            }
            return 0u;
        });
        const auto restaurants = all_restaurants();
        for (const guest::addr f : {0x4d9de0u, 0x4d9ef0u, 0x4da000u})
            same("raids", [&] {
                Hash h;
                seed(4);
                found_stations(2);
                city().police_donations()[0] = 24'000;
                for (sim::Restaurant* r : restaurants) for (int twice = 0; twice < 2; ++twice) { const uint32_t started = at_city(f, {to_guest(r)}); if (f == 0x4da000) add(h, started); }
                if (f != 0x4da000) for (uint32_t result : {1u, 2u}) at_city(0x4dc330, {result, result - 1});
                return h.value();
            });
    });
}

TEST_P(CityLifeCompare, Time) {
    on_guest([] {
        same("weather and events", [&] {
            Hash h;
            sim::Clock& clock = sim::game().clock();
            for (int quarter = 0; quarter < 4; ++quarter)
                for (int hour = 0; hour < 24; ++hour) {
                    clock.shown_quarter = uint8_t(quarter);
                    clock.quarter = uint8_t(hour & 3); // must not matter
                    clock.hour = uint8_t(hour);
                    add(h, at_city(0x4dc6a0));
                    at_city(0x4dca00);
                    add(h, uint32_t(city().event() * 100 + city().hours_to_event()));
                    add(h, at_city(0x4dca70));
                }
            return h.value();
        });
        same("beginning of an event", [&] { for_seeds(8, [&] { city().event() = int32_t(sim::random().in_range(0, 7)); at_city(0x4dca80); }); return 0u; });
        same("small functions", [&] {
            Hash h;
            at_city(0x4dcb30, {0});
            at_city(0x4dcb30, {1});
            at_city(0x4d8d30, {4});
            seed(8);
            add(h, at_city(0x4d8c80, {3, 0x17, 0}));
            add(h, at_city(0x4d8c80, {2, 5, 1}));
            at_city(0x4d8610, {sim::game().staff().find(0)});
            const guest::addr id = guest::alloc(4);
            for (uint32_t i : {0u, 3u, 100'002u, 5000u}) { add(h, at_city(0x4d8120, {i, id})); add(h, at_city(0x4d8120, {i, 0})); add(h, ref<uint32_t>(id)); }
            for_seeds(40, [&] { at_city(0x4dc760, {sim::random().in_range(0, 5)}); });
            return h.value();
        });
        same("settings and rivals", [&] {
            seed(8);
            at_city(0x4dc080);
            auto& settings = ref<sim::GameSettings>(0x57bb20);
            Hash h;
            add_all(h, &settings, sizeof settings);
            settings.start_headquarters = 1;
            for (uint8_t free_game : {0, 1}) {
                settings.free_game = free_game;
                settings.rivals_have_restaurants = 1;
                for (int i = 1; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) at_city(0x4dc0f0, {to_guest(c)});
            }
            return h.value();
        });
        for (uint32_t year_ends : {0u, 1u})
            same("days", [&] {
                for_seeds(5, [&] {
                    for (auto* a : items<sim::Applicant>(city().applicants())) a->employee->age() = int32_t(sim::random().in_range(18, 70));
                    seed(sim::random().in_range(0, 30'000));
                    at_city(0x4da480, {year_ends});
                });
                return 0u;
            });
    });
}

TEST_P(CityLifeCompare, Hours) {
    on_guest([] {
        // The clock stands still, so nobody walks; everything else in the city goes on for ten days.
        for (uint32_t s = 1; s <= 4; ++s)
            same("ten days", [&] {
                seed(s * 1237);
                for (uint32_t hour = 0; hour < 240; ++hour) {
                    if (hour == 30) { city().contest_hours() = 12; city().contest_duration() = 15; city().contest_prize() = 5000; }
                    if (hour % 60 == 7) city().hours_to_event() = 2;
                    at_city(0x4d8d50, {hour % 24});
                    if (hour % 24 == 23) at_city(0x4da480, {hour == 119});
                }
                return 0u;
            });
    });
}

TEST_P(CityLifeCompare, Files) {
    replace(Stream::kWrite, Stream::write, 8);
    on_guest([] {
        const auto written = [](Hash& h) {
            Stream::bytes.clear();
            at_city(0x4d7090, {to_guest(&city())}); // nothing looks at the stream itself
            add(h, uint32_t(Stream::bytes.size()));
            add_all(h, Stream::bytes.data(), Stream::bytes.size());
        };
        same("save", [&] {
            Hash h;
            written(h);
            for (int32_t i = 0; i < 0x1158 / 4; ++i) // other values in all fields, except the pointers and lists
                if (const int32_t at = i * 4; (at > 0 && at < 0xc18) || (at >= 0xc38 && at < 0xfa0) || at >= 0xfe4) city().field<int32_t>(size_t(at)) = i * 7919;
            written(h);
            return h.value();
        });
        // All text files of cities.
        sim::Archives& archives = *ref<sim::Ptr<sim::Archives>>(0x57c5d8);
        std::vector<guest::addr> names;
        for (int32_t a = 0; a < archives.count; ++a)
            for (int32_t i = 0; i < *archives.archives[a].count; ++i) {
                const std::string path = archives.archives[a].entries[i].name.get();
                if (!path.ends_with(".ini")) continue;
                const std::string name = path.substr(path.find_last_of("\\/") + 1);
                names.push_back(guest::alloc(uint32_t(name.size() + 1)));
                std::strcpy(guest::ptr<char>(names.back()), name.c_str());
            }
        EXPECT_EQ(names.size(), 10u);
        for (const guest::addr name : names) EXPECT_NE(guest::call(0x4db430, {to_guest(&archives), name}), 0u) << guest::ptr<char>(name);
        same("text files", [&] {
            Hash h;
            for (const guest::addr name : names) {
                const guest::addr file = guest::call(0x4db430, {to_guest(&archives), name});
                if (!file) return 0u;
                add_all(h, guest::ptr(file), sizeof(sim::CityFile));
            }
            const guest::addr missing = guest::alloc(8);
            std::strcpy(guest::ptr<char>(missing), "no.ini");
            add(h, guest::call(0x4db430, {to_guest(&archives), missing}));
            return h.value();
        });
        same("destroy", [] { at_city(0x4d73c0); return 0u; });
    });
}
