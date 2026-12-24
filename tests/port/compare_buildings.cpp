#include "installed.h"
#include "port/recipes.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/missions.h"
#include "sim/player.h"
#include "sim/restaurant.h"
#include "sim/warehouse.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kNew = 0x54e221;
uint32_t random(uint32_t n) { return call(0x4034b0, {n}); }
uint32_t flag(uint32_t eax) { return eax & 0xff; }

class BuildingCompare : public Compare {
protected:
    std::vector<addr> buildings;
    addr city = 0, map = 0, out = 0;
    void open(const char* save) {
        ASSERT_NO_FATAL_FAILURE(load(save));
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
        auto& c = *sim::game().city(sim::game().current_city());
        city = to_guest(&c);
        map = to_guest(c.map().get());
        for (int i = 0; i < c.buildings().count; ++i) buildings.push_back(c.buildings().find(i));
        ASSERT_GE(buildings.size(), 50u);
        out = guest::alloc(64);
    }
    static void install() { port::set_employee_ports(); port::set_building_ports(); port::set_city_ports(); install_all(port::building_functions()); }
    static sim::Building& building(addr a) { return ref<sim::Building>(a); }
    // Results that are lists.
    static void add_list(Hash& h, addr list) { const auto& l = ref<sim::List>(list); h.add(uint32_t(l.count)); for (int i = 0; i < l.count; ++i) h.add(l.find(i)); }
};
} // namespace

TEST_F(BuildingCompare, Facts) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        const Comparison c = native.compare([&] {
            Hash h;
            seed(4);
            for (const addr b : buildings) {
                for (const addr f : {0x4d2320, 0x4d2360, 0x4d22c0, 0x4d2e40, 0x4d2e60, 0x4d2e80, 0x4d2fd0, 0x4d3080}) h.add(thiscall(f, b));
                for (uint32_t role = 0; role < 0x30; role += 3) { h.add(thiscall(0x4d2aa0, b, {role})); h.add(thiscall(0x4d2ae0, b, {role})); }
                h.add(thiscall(0x4d2e10, b, {map, 1}));
                if (building(b).visitors().count) { h.add(thiscall(0x4d2a60, b, {0})); h.add(flag(thiscall(0x4d2a90, b, {0}))); }
            }
            for (int type = -1; type < 0x24; ++type) for (uint32_t sale = 0; sale < 2; ++sale) add_list(h, thiscall(0x4d59c0, city, {uint32_t(type), buildings[size_t(type + 1) * 3 % buildings.size()], sale}));
            for (const addr f : {0x4d5ab0, 0x4d5b90, 0x4d5c40}) add_list(h, thiscall(f, city));
            thiscall(0x4d5940, city);
            // Every picture and every type, on one building. The price depends on the place, too.
            const addr copy = call(kNew, {0x9c});
            thiscall(0x4d1cb0, copy, {0});
            std::memcpy(ptr(copy), ptr(buildings[7]), 0x58);
            for (uint32_t sprite = 1780; sprite < 2480; ++sprite) {
                thiscall(0x4d2b40, copy, {sprite});
                for (const addr f : {0x4d2e40, 0x4d2e60, 0x4d2e80, 0x4d3080}) h.add(thiscall(f, copy));
                h.add_bytes(ptr(copy), 0x58);
            }
            building(copy).sprite() = building(buildings[7]).sprite();
            h.add(uint32_t(building(copy).more_doors().count));
            for (uint32_t node = 3; node < 60; node += 7) {
                const addr at = ref<addr>(map + 0x9c) + node * 0x28;
                building(copy).type() = node % 2 ? sim::BuildingType::Bank : sim::BuildingType::UndergroundStation;
                thiscall(0x4d2280, copy, {at});
                h.add_bytes(ptr(at), 0x28);
                h.add_bytes(ptr(copy), 0x58);
                building(copy).more_doors().add(node);
                h.add(thiscall(0x4d22c0, copy));
            }
            thiscall(0x4d2a00, copy, {2});
            h.add_bytes(ptr(to_guest(building(copy).advertising().get())), 0x1c);
            thiscall(0x4d1cb0, call(kNew, {0x9c}), {0});
            for (size_t place = 0; place < buildings.size(); place += 5) for (int type = -1; type < 0x26; ++type) {
                building(copy).place() = building(buildings[place]).place();
                building(copy).type() = sim::BuildingType(type);
                building(copy).for_rent() = building(copy).for_sale() = building(copy).price() = 0;
                thiscall(0x4d2b90, copy);
                h.add_bytes(ptr(copy), 0x58);
            }
            thiscall(0x4d2200, copy);
            return h.value();
        });
        EXPECT_TRUE(c) << c;
    });
}

TEST_F(BuildingCompare, Prices) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        int rented = 0, bought = 0;
        for (uint32_t round = 0; round < 6; ++round) {
            const auto run = [&] {
                Hash h;
                seed(round + 2);
                auto& c = ref<sim::City>(city);
                c.price_level() = 0.5f + float(random(1000)) / 700;
                c.rents() = 0.5f + float(random(1000)) / 700;
                for (int i = 0; i < 6; ++i) c.mayor_favour()[i] = int32_t(random(130));
                sim::Missions& m = *sim::game().player(0)->missions();
                for (size_t i = 0; i < buildings.size(); ++i) {
                    const addr b = buildings[i];
                    if (i % 7 != round && !building(b).for_rent()) continue;
                    for (int32_t* const f : {&m.free_warehouse(), &m.free_restaurant(), &m.half_rent(), &m.no_rent(), &m.cheap_restaurant(), &m.cheap_headquarters(), &m.free_headquarters(), &m.dear_warehouse(),
                                             &m.dear_restaurant(), &m.dear_rent(), &m.dear_headquarters()}) *f = random(4) == 0;
                    thiscall(0x4d5cf0, city, {b, out, out + 4, out + 8});
                    h.add_bytes(ptr(out), 12);
                    for (uint32_t work = 1; work < 5; ++work) for (const uint32_t company : {0u, 1u, 3u}) {
                        h.add(thiscall(0x4d5dd0, city, {b, work, out, out + 4, company, company ? out + 8 : 0}));
                        h.add_bytes(ptr(out), 12);
                        rented += ref<int32_t>(out) > 0;
                        bought += ref<int32_t>(out + 4) > 0;
                    }
                    const int32_t owner = building(b).company();
                    building(b).company() = int32_t(random(6));
                    for (int size = -1; size < 4; ++size) h.add(thiscall(0x4d6260, city, {b, uint32_t(size)}));
                    building(b).company() = owner;
                }
                for (uint32_t work = 0; work < 6; ++work) for (int level = -1; level < 7; ++level) h.add(thiscall(0x4d6390, city, {work, uint32_t(level)}));
                return h.value();
            };
            const Comparison c = native.compare(run);
            ASSERT_TRUE(c) << round << ": " << c;
            if (round == 5) run();
        }
        EXPECT_GT(rented, 0);
        EXPECT_GT(bought, 0);
    });
}

TEST_F(BuildingCompare, SavedCity) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        for (const bool older : {false, true}) {
            const Comparison c = native.compare([&] {
                Hash h;
                Stream::bytes.clear();
                thiscall(0x4d7090, city, {1});
                if (older) { Stream::bytes[4 + 4 + 32 + 4 + 24] = 0x10; Stream::bytes.erase(Stream::bytes.begin() + 100, Stream::bytes.begin() + 108); }
                h.add_bytes(Stream::bytes.data(), Stream::bytes.size());
                const addr copy = call(kNew, {0x1158});
                std::memset(ptr(copy), 0, 0x1158);
                Stream::read_at = 0;
                if (older) {
                    thiscall(0x4013a0, copy + 0xfac, {0});
                    thiscall(0x4013a0, copy + 0xfc8, {0});
                    thiscall(0x4d6cb0, copy, {1});
                } else thiscall(0x4d4800, copy, {1});
                h.add(uint32_t(Stream::read_at));
                for (int i = 0; i < 40; ++i) thiscall(0x4d2200, ref<sim::City>(copy).buildings().find(i));
                return h.value();
            });
            EXPECT_TRUE(c) << older << ": " << c;
        }
    });
}

TEST_F(BuildingCompare, Visitors) {
    ASSERT_NO_FATAL_FAILURE(open("staff-and-chair.piz"));
    on_guest([&] {
        const Installed native(install);
        for (uint32_t round = 0; round < 10; ++round) {
            const Comparison c = native.compare([&] {
                Hash h;
                seed(round * 77 + 1);
                auto& people = sim::game().people();
                for (int i = 0; i < 40; ++i) {
                    const addr b = buildings[random(uint32_t(buildings.size()))], p = people.find(int32_t(random(uint32_t(people.count))));
                    thiscall(0x4d28f0, b, {p});
                    if (random(2)) thiscall(0x4d28f0, b, {p});
                    if (random(4) == 0) ref<sim::Person>(p).bubble() = sim::Bubble::OnThePhone;
                    if (random(3) == 0) ref<sim::Person>(p).building() = &building(b);
                    if (random(3) == 0) h.add(flag(thiscall(0x4d2960, b, {p, random(2)})));
                    if (random(5) == 0) h.add(flag(thiscall(0x4d29d0, b, {p})));
                }
                int evicted = 0;
                for (const addr b : buildings) if (building(b).visitors().count && evicted++ < 2) thiscall(0x4d2f10, b);
                h.add(uint32_t(evicted));
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}

TEST_F(BuildingCompare, OnTheMap) {
    ASSERT_NO_FATAL_FAILURE(open("staff-and-chair.piz"));
    on_guest([&] {
        const Installed native(install);
        for (uint32_t round = 0; round < 8; ++round) {
            const Comparison c = native.compare([&] {
                Hash h;
                seed(round * 5 + 1);
                for (int i = 0; i < 30; ++i) {
                    const addr b = buildings[random(uint32_t(buildings.size()))];
                    thiscall(0x4d2d10, b, {map, 1u << random(7)});
                    if (random(2)) thiscall(0x4d2d10, b, {map, 3});
                    if (random(2)) thiscall(0x4d2d80, b, {map, 1u << random(7)});
                    h.add(thiscall(0x4d2e10, b, {map, 1u << random(7)}));
                    if (random(3) == 0) thiscall(0x4d2d80, b, {map, uint32_t(-1)});
                    if (random(3) == 0) thiscall(0x4d2fa0, b, {map, random(9)});
                    if (random(2)) thiscall(0x4d3020, b, {map, random(2) ? 0 : uint32_t(-1)});
                    if (random(4) == 0) thiscall(0x4d23b0, b);
                }
                add_list(h, thiscall(0x4d5ab0, city));
                for (const addr b : buildings) if (building(b).company() == 0 || random(40) == 0) {
                    constexpr uint32_t kSprites[] = {0x858, 0x840, 0x864, 0x7fc, 0x81c};
                    const uint32_t type = random(2) ? 0x0f : random(0x24);
                    if (type == 0x0f) building(b).company() = 0;
                    thiscall(0x4d2420, b, {type, kSprites[random(5)] + random(4)});
                }
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}

TEST_F(BuildingCompare, Warehouses) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        int shops = 0;
        for (int i = 0; i < 8; ++i) if (sim::game().company(0)->restaurants().at<sim::Restaurant>(i)) ++shops;
        ASSERT_GE(shops, 1);
        for (uint32_t round = 0; round < 8; ++round) {
            const Comparison c = native.compare([&] {
                Hash h;
                seed(round * 13 + 1);
                const addr w = thiscall(0x513c90, call(kNew, {0x150}), {0});
                std::memset(ptr(w + 4), 0, 30);
                std::strcpy(ptr<char>(w + 4), "Store");
                auto& warehouse = ref<sim::Warehouse>(w);
                h.add_bytes(ptr(w), 0x40);
                warehouse.company() = round % 5 == 4 ? 1 : 0;
                warehouse.city() = sim::game().current_city();
                warehouse.level() = int32_t(round % 3);
                warehouse.building() = &building(buildings[random(uint32_t(buildings.size()))]);
                warehouse.rent() = 321;
                const auto facts = [&] {
                    for (const addr f : {0x514320, 0x5144f0, 0x5144a0, 0x514240}) h.add(thiscall(f, w));
                    for (uint32_t r = 0; r < 25; ++r) { h.add(thiscall(0x5140b0, w, {r})); h.add(flag(thiscall(0x514220, w, {r}))); h.add(thiscall(0x514260, w, {r})); }
                };
                h.add(thiscall(0x5142c0, w, {0}));                                      // empty, without a supplier
                thiscall(0x514330, w);
                thiscall(0x514450, w, {uint32_t(-1)});
                warehouse.supplier() = int32_t(round % 5);
                facts();
                thiscall(0x514330, w);
                for (int hour = 0; hour < 9; ++hour) thiscall(0x513f50, w, {uint32_t(hour)});
                thiscall(0x514330, w);
                thiscall(0x514330, w);
                if (warehouse.company() == 0) for (int r = 0; r < shops; ++r) {
                    const auto id = uint32_t(sim::game().company(0)->restaurants().at<sim::Restaurant>(r)->number());
                    h.add(thiscall(0x5141c0, w, {id}));
                    h.add(thiscall(0x5141c0, w, {id}));
                    for (uint32_t n = random(4); n; --n) h.add(ref<uint32_t>(thiscall(0x5142c0, w, {id}) + 4));
                }
                facts();
                warehouse.is_built() = 0;
                thiscall(0x5140e0, w);
                thiscall(0x514100, w, {port::bits(777.7f), 0});
                Stream::bytes.clear();
                thiscall(0x513e50, w, {1});
                h.add_bytes(Stream::bytes.data(), Stream::bytes.size());
                Stream::read_at = 0;
                thiscall(0x513c90, call(kNew, {0x150}), {1});
                if (warehouse.company() == 0) thiscall(0x514080, w, {sim::game().company(0)->restaurants().find(0)});
                for (int n = 0; n < 45 && warehouse.stock().count > 3; ++n) thiscall(0x5142c0, w, {99}); // until the supplier is called
                thiscall(0x514450, w, {(round + 1) % 5});
                facts();
                thiscall(0x513ff0, w);
                for (uint32_t r = 100; r < 125; ++r) h.add(thiscall(0x5141c0, w, {r}));
                facts();
                thiscall(0x513fe0, w);
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}
