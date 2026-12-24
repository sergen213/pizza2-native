#include "installed.h"
#include "port/recipes.h"
#include "sim/car.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/restaurant.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kNew = 0x54e221;
uint32_t random(uint32_t n) { return call(0x4034b0, {n}); }

class CityCompare : public Compare {
protected:
    addr game_at = 0, city = 0;
    void open(const char* save, bool own_streams = true) {
        ASSERT_NO_FATAL_FAILURE(load(save));
        if (own_streams) {
            replace(Stream::kWrite, Stream::write, 8);
            replace(Stream::kRead, Stream::read, 8);
        }
        game_at = to_guest(&sim::game());
        city = to_guest(sim::game().city(sim::game().current_city()));
    }
    static void install() {
        port::game_ms = [] { return guest::call(ref<addr>(0x55c294)); };
        port::set_employee_ports(); port::set_building_ports(); port::set_city_ports();
        install_all(port::employee_functions()); install_all(port::building_functions()); install_all(port::city_functions());
    }
};
} // namespace

// A whole new city: file, map, buildings, inhabitants, cars.
TEST_F(CityCompare, NewCity) {
    ASSERT_NO_FATAL_FAILURE(open("one-restaurant.piz", false));
    on_guest([&] {
        const Installed native(install);
        for (const char* const name : {"Ber ", "lon"}) {
            const addr text = guest::alloc(32);
            std::strcpy(ptr<char>(text), name);
            const Comparison c = native.compare([&] {
                seed(uint32_t(name[0]));
                const addr fresh = thiscall(0x4d44e0, call(kNew, {0x1158}), {text, 0});
                thiscall(0x482740, game_at, {fresh, 230, 2});
                Hash h;
                h.add_bytes(ptr(text), 16);
                h.add(uint32_t(ref<sim::City>(fresh).buildings().count));
                h.add(uint32_t(sim::game().people().count));
                return h.value();
            });
            EXPECT_TRUE(c) << name << c;
            const addr fresh = thiscall(0x4d44e0, call(kNew, {0x1158}), {text, 0});
            thiscall(0x4d5650, fresh);
            EXPECT_GT(ref<sim::City>(fresh).buildings().count, 50) << name;
        }
    });
}

TEST_F(CityCompare, People) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        auto& shops = sim::game().company(0)->restaurants();
        ASSERT_GE(shops.count, 1);
        for (uint32_t round = 0; round < 8; ++round) {
            const Comparison c = native.compare([&] {
                seed(round * 17 + 3);
                Hash h;
                const addr shop = shops.find(int32_t(round) % shops.count);
                for (const uint32_t role : {0x1au, 0x1bu, 0x2bu, 0x0du}) h.add(thiscall(0x4d50a0, city, {role, shop}));
                h.add(thiscall(0x4d5160, city, {round, 0x2e, to_guest(ref<sim::Restaurant>(shop).building().get())}));
                h.add(thiscall(0x4d5250, city, {1 + round % 3, shop}) & 0xff);
                thiscall(0x4d5360, city, {shop});
                thiscall(0x4d54a0, city, {shop});
                thiscall(0x4d54a0, city, {shop});
                thiscall(0x4d5580, city, {shop});
                thiscall(0x4d5580, city, {shops.find(int32_t(round + 1) % shops.count)});
                const addr b = ref<sim::City>(city).buildings().find(int32_t(random(90))), out = guest::current()->stack_base + 0x800;
                thiscall(0x4d31b0, b, {out, out + 4});
                h.add_bytes(ptr(out), 8);
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}

TEST_F(CityCompare, Cars) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        auto& cars = sim::game().cars();
        ASSERT_GE(cars.count, 10);
        sim::host().enter(&ref<sim::City>(city).map()->field<uint32_t>(0xc0)); // the search for ways: see Installed::compare
        for (uint32_t round = 0; round < 6; ++round) {
            const Comparison c = native.compare([&] {
                seed(round * 7 + 2);
                Hash h;
                std::vector<addr> copies;
                for (int i = int(round); i < cars.count; i += 6) {
                    const addr car = cars.find(i);
                    h.add(thiscall(0x4d3530, car) & 0xff);
                    if (i % 4 == 0) thiscall(0x4d3680, car);
                    if (i % 4 == 1) thiscall(0x4d3600, car);
                    if (i % 4 != 2) thiscall(0x4d35e0, car);
                    h.add(thiscall(0x4d3530, car) & 0xff);
                    Stream::bytes.clear();
                    thiscall(0x4d3490, car, {1});
                    h.add_bytes(Stream::bytes.data(), Stream::bytes.size());
                    Stream::read_at = 0;
                    const addr copy = thiscall(0x4d3260, call(kNew, {0x14}), {1});
                    h.add(uint32_t(Stream::read_at));
                    copies.push_back(copy);
                }
                for (size_t i = 0; i < copies.size(); i += 3) thiscall(0x4d3280, copies[i]);     // they stay in the map's chain of figures
                h.add(thiscall(0x4d31f0, call(kNew, {0x14}), {uint32_t(sim::game().current_city())}));
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}
