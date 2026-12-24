#include "installed.h"
#include "port/recipes.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/employee.h"
#include "sim/game.h"
#include "sim/names.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kNew = 0x54e221;
uint32_t random(uint32_t n) { return call(0x4034b0, {n}); }

class EmployeeCompare : public Compare {
protected:
    std::vector<addr> staff;
    void open(const char* save) {
        ASSERT_NO_FATAL_FAILURE(load(save));
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
        auto& all = sim::game().staff();
        for (int i = 0; i < all.count; ++i) staff.push_back(all.find(i));
        ASSERT_GE(staff.size(), 10u);
    }
    static void install() { port::set_employee_ports(); install_all(port::employee_functions()); }
    static sim::Employee& employee(addr a) { return ref<sim::Employee>(a); }
};
} // namespace

TEST_F(EmployeeCompare, Values) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        const Comparison c = native.compare([&] {
            Hash h;
            seed(3);
            const addr player = to_guest(sim::game().player(0).get());
            for (const addr e : staff) for (const int age : {0, 18, 50, 51, 55, 56, 60, 90}) {
                employee(e).age() = age;
                if (age != 18) for (int v = 0; v < 4; ++v) employee(e).pending(sim::Employee::Value(v)) = int(random(5)) - 2;
                for (const addr f : {0x4d3910, 0x4d3930, 0x4d3f90, 0x4d3fc0, 0x4d3fe0, 0x4d4000, 0x4d40d0}) h.add(thiscall(f, e));
                for (const addr f : {0x4d42c0, 0x4d42e0, 0x4d42f0, 0x4d4310}) h.add(uint32_t(uint8_t(thiscall(f, e))));
                for (uint32_t job = 0; job < 5; ++job) {
                    employee(e).profession() = sim::Profession(job);
                    h.add(thiscall(0x4d3990, e, {0}));
                    h.add(thiscall(0x4d3990, e, {player}));
                }
                for (uint32_t m = 0; m < 5; ++m) h.add(thiscall(0x4d4330, e, {m}));
                for (uint32_t k = 0; k < 5; ++k) { h.add(thiscall(0x4d3940, e, {k, uint32_t(-1)})); h.add(thiscall(0x4d3940, e, {k, 1})); }
                thiscall(0x4d3ef0, e, {uint32_t(age)});
                thiscall(0x4d4480, e);
            }
            for (const addr e : staff) {
                Stream::bytes.clear();
                thiscall(0x4d3ba0, e, {1});
                h.add_bytes(Stream::bytes.data(), Stream::bytes.size());
                Stream::read_at = 0;
                thiscall(0x4d36f0, call(kNew, {0x828}), {1});
                h.add(uint32_t(Stream::read_at));
            }
            return h.value();
        });
        EXPECT_TRUE(c) << c;
    });
}

TEST_F(EmployeeCompare, Hours) {
    ASSERT_NO_FATAL_FAILURE(open("staff-and-chair.piz"));
    on_guest([&] {
        const Installed native(install);
        for (uint32_t round = 0; round < 15; ++round) {
            const Comparison c = native.compare([&] {
                seed(round * 919 + 5);
                constexpr int16_t kBubbles[] = {-1, 0x11, 0x21, 0x24, 0x25, 0x26, 0x27};
                for (const addr e : staff) {
                    auto& x = employee(e);
                    if (round % 3 == 0) x.motivation() = int(random(60));
                    if (round % 3 == 1) x.base_health() = int(random(60));
                    for (int v = 0; v < 4; ++v) if (random(2)) x.pending(sim::Employee::Value(v)) = int(random(9)) - (round % 2 ? 4 : 0);
                    if (sim::Person* const p = x.person()) thiscall(0x507550, to_guest(p), {uint32_t(kBubbles[random(7)])});
                    for (int hour = 0; hour < 5; ++hour) thiscall(0x4d4170, e);
                    thiscall(0x4d43a0, e, {round % 5});
                    thiscall(0x4d4170, e);
                    for (const addr f : {0x4d4120, 0x4d4130, 0x4d4140, 0x4d4150, 0x4d4160}) if (random(2)) thiscall(f, e, {random(100)});
                    thiscall(0x4d4070, e, {random(3)});
                }
                return 0u;
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}

TEST_F(EmployeeCompare, Leaving) {
    ASSERT_NO_FATAL_FAILURE(open("staff-and-chair.piz"));
    on_guest([&] {
        const Installed native(install);
        int employed = 0;
        for (size_t i = 0; i < staff.size(); ++i) {
            const bool has_work = employee(staff[i]).restaurant() != -1;
            employed += has_work;
            if (!has_work && i % 5) continue;
            for (const bool inside : {false, true}) {
                const Comparison c = native.compare([&] {
                    seed(uint32_t(i) + 9);
                    if (inside) employee(staff[i]).person()->inside() = 1;
                    if (has_work) thiscall(0x4d3cf0, staff[i]);
                    return 0u;
                });
                ASSERT_TRUE(c) << i << ": " << c;
                const Comparison d = native.compare([&] {
                    seed(uint32_t(i) + 9);
                    if (inside) employee(staff[i]).person()->inside() = 1;
                    thiscall(0x4d3e30, staff[i]);
                    thiscall(0x4d3e30, staff[i]);
                    return 0u;
                });
                ASSERT_TRUE(d) << i << ": " << d;
            }
        }
        EXPECT_GE(employed, 3);
    });
}

TEST_F(EmployeeCompare, Applicants) {
    ASSERT_NO_FATAL_FAILURE(open("third-quarter.piz"));
    on_guest([&] {
        const Installed native(install);
        for (uint32_t round = 0; round < 20; ++round) {
            const Comparison c = native.compare([&] {
                seed(round * 31 + 7);
                Hash h;
                ref<uint8_t>(0x57bb20) = round % 2;
                for (int n = 0; n < sim::game().cities().count; ++n) {
                    auto& city = *sim::game().cities().at<sim::City>(n);
                    if (round % 4 == 0) city.special() = 7;
                    const addr at = to_guest(&city);
                    for (int job = -1; job < 5; ++job) {
                        h.add(thiscall(0x4d6ba0, at, {uint32_t(job)}));
                        h.add(thiscall(0x4d6af0, at, {uint32_t(job)}));
                        if (job == int(round % 5) - 1) h.add(thiscall(0x4d4940, at, {uint32_t(job)}));
                    }
                    for (size_t i = round; i < staff.size(); i += 20) h.add(thiscall(0x4d6a90, at, {staff[i]}));
                    for (uint32_t left = 3; left && city.applicants().count; --left) {
                        const addr a = thiscall(0x4d6ad0, at, {random(uint32_t(city.applicants().count))});
                        if (left % 2) h.add(uint32_t(uint8_t(thiscall(0x4d6c00, at, {a}))));
                        else h.add(uint32_t(uint8_t(thiscall(0x4d6c10, at, {ref<addr>(a)}))));
                    }
                }
                h.add(thiscall(0x4d3730, call(kNew, {0x828}), {uint32_t(-1), round % 4}));
                return h.value();
            });
            ASSERT_TRUE(c) << round << ": " << c;
        }
    });
}

TEST_F(EmployeeCompare, Names) {
    ASSERT_NO_FATAL_FAILURE(open("one-restaurant.piz"));
    on_guest([&] {
        const Installed native(install);
        const addr text = guest::alloc(0x200), title = guest::alloc(16), file = guest::alloc(64), error = guest::alloc(4), archives = ref<addr>(0x57c5d8);
        std::strcpy(ptr<char>(title), "Don");
        const Comparison c = native.compare([&] {
            seed(77);
            Hash h;
            for (uint32_t i = 0; i < 200; ++i) {
                const addr names = ref<addr>(0x57ba10);
                if (i % 3 == 0) thiscall(0x403020, names, {i % 2, text});
                if (i % 3 == 1) thiscall(0x4030f0, names, {i % 2, text, title});
                if (i % 3 == 2) thiscall(0x403150, names, {text, title});
                h.add_bytes(ptr(text), std::strlen(ptr<char>(text)));
            }
            return h.value();
        });
        EXPECT_TRUE(c) << c;
        int found = 0;
        std::vector<std::string> files{"names_ber.txt", "names_lon.txt", "names_nowhere.txt"};
        for (int i = 0; i < sim::game().cities().count; ++i) files.push_back("names_" + std::string(&sim::game().cities().at<sim::City>(i)->field<char>(0x44)) + ".txt");
        for (const std::string& name : files) {
            std::strcpy(ptr<char>(file), name.c_str());
            const auto run = [&] {
                Hash h;
                const addr names = call(kNew, {0x18});
                thiscall(0x402cf0, names, {archives, file, error});
                const auto& table = ref<sim::NameTable>(names);
                h.add(ref<uint32_t>(error));
                h.add(uint32_t(table.family_count));
                if (!ref<uint32_t>(error)) for (const auto& [list, count] : {std::pair{table.first_male, table.first_male_count}, {table.first_female, table.first_female_count}, {table.family, table.family_count}})
                    for (int i = 0; i < count; ++i) h.add_bytes(list[i].text, std::strlen(list[i].text));
                thiscall(0x402fe0, names);
                return h.value();
            };
            const Comparison d = native.compare(run);
            EXPECT_TRUE(d) << name << ": " << d;
            thiscall(0x402cf0, call(kNew, {0x18}), {archives, file, error});
            found += ref<uint32_t>(error) == 0;
        }
        EXPECT_GE(found, 2);
    });
}
