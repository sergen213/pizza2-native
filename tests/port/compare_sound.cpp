#include "installed.h"
#include "sound_recorder.h"
#include <algorithm>
#include <fstream>
#include <random>
#include "port/sound.h"
#include "sim/animation.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/restaurant.h"
#include "sim/sound.h"
#include "sim/sprite_library.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::Call, guest::ptr, guest::ref, guest::thiscall, guest::call, guest::to_guest;
constexpr addr kSound = 0x57ba0c, kEngine = 0x542b50, kNew = 0x54e221;
constexpr uint32_t kSoundBytes = 0x264;

class SoundCompare : public Compare {
protected:
    static sim::Sound& sound() { return ref<sim::Sound>(ref<addr>(kSound)); }
    static void install() {
        install_all(port::sound_functions());
        sim::set_sound_ports(g_ports);
    }
    // Shows the first line that differs. The copies leave their records in files.
    void expect_same(const Installed& native, const std::string& what, const std::function<void()>& run, CompareOptions o = {}) {
        original_engine();
        const auto files = {dir / "first.txt", dir / "second.txt"};
        const pid_t parent = getpid();
        const Comparison c = native.compare([&, parent] {
            run();
            const bool second = ref<uint8_t>(0x548040) == 0xe9;     // a native function is in place
            if (getpid() != parent) std::ofstream(*(files.begin() + second)) << g_record.text;
            return g_record.hash.value();
        }, o);
        std::ifstream a(*files.begin()), b(*(files.begin() + 1));
        std::string x, y;
        size_t line = 0;
        while (std::getline(a, x)) { if (++line; !std::getline(b, y) || x != y) break; x = y = ""; }
        EXPECT_TRUE(c) << what << ": " << c << "\n line " << line << ": original '" << x << "' native '" << y << "'";
        lines += line;
    }
    size_t lines = 0;
};
uint32_t arg(int32_t v) { return uint32_t(v); }
} // namespace

// Every function that the rest of the game calls, in random order with random arguments, in many states of the game.
TEST_F(SoundCompare, EverythingTheGameAsksFor) {
    load("third-quarter.piz");
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        const Installed native(install);
        auto& game = sim::game();
        std::vector<addr> restaurants{0};
        for (int c = 0; c < sim::kCompanies; ++c)
            if (sim::Company* const company = game.company(c).get())
                for (int i = 0; i < company->restaurants().live; ++i) restaurants.push_back(company->restaurants().find(i));
        ASSERT_GE(restaurants.size(), 3u);
        const addr s = ref<addr>(kSound), buffer = guest::alloc(16);
        for (uint32_t seed = 1; seed <= 60; ++seed) {
            expect_same(native, "seed " + std::to_string(seed), [&] {
                std::mt19937 random(seed);
                const auto below = [&](int n) { return int(random() % uint32_t(n)); };
                g_record.seed = seed * 77;
                sim::Sound& me = sound();
                me.device() = original_engine();
                me.on() = true;
                constexpr uint32_t kVolumes[] = {0, 1, 99, 3000, 5000, 5001, 7777, 10000};
                me.volume(sim::Volume::Effects) = kVolumes[seed % 8];
                for (int i = 0; i < sim::kEffects; ++i) me.effect(i) = 100 + uint32_t(i);
                me.restaurant_group() = 200; me.city_group() = 201;
                me.music_stream() = me.statement_stream() = me.sample_stream() = 0;
                sim::SpriteLibrary& library = ref<sim::SpriteLibrary>(ref<addr>(0x57c5cc));
                sim::AnimationSet& planes = *library.planes();
                sim::Map& map = *game.city(game.current_city())->map();
                const addr slot = to_guest(&game);
                for (int step = 0; step < 400; ++step) {
                    if (step % 7 == 0) {
                        game.view() = below(3) ? 4 : below(24);
                        game.shown_restaurant() = ptr<sim::Restaurant>(restaurants[size_t(below(int(restaurants.size())))]);
                        game.view_height() = below(3);
                        map.wanted_view_x() = below(4000) - 1000; map.wanted_view_y() = below(4000) - 1000;
                        for (int i = 0; i < sim::kCompanies; ++i) {
                            const int plane = below(planes.capacity() + 2) - 1;
                            library.company_planes()[i] = plane;
                            if (planes.valid(plane)) { planes.animations()[plane].running = uint8_t(below(3) != 0); planes.set_position(plane, below(3000) - 500.25, below(3000) - 300.75); }
                        }
                        game.clock().hour = uint8_t(below(24));
                    }
                    const addr r = below(3) ? game.shown_restaurant().value : restaurants[size_t(below(int(restaurants.size())))];
                    const uint32_t flag = random() % 2, kind = random();
                    switch (below(46)) {
                    case 0: thiscall(0x547580, s); break;
                    case 1: thiscall(0x5476f0, s); break;
                    case 2: thiscall(0x547770, s, {buffer}); break;
                    case 3: { ref<sim::SoundOptions>(buffer) = {1, flag != 0, {}, kVolumes[kind % 8], kVolumes[kind / 8 % 8], kVolumes[kind / 64 % 8]}; thiscall(0x5477a0, s, {buffer}); break; }
                    case 4: thiscall(0x5479c0, s, {flag}); break;
                    case 5: case 6: thiscall(0x547ba0, s, {kind % 3 ? kind % 10001 : kVolumes[kind / 3 % 8]}); break;
                    case 7: thiscall(0x547c60, s, {kind % 4}); break;
                    case 8: thiscall(0x547de0, s); break;
                    case 9: case 10: case 11:
                        if (kind % 9 == 0) { ref<addr>(0x57c670) = 0; thiscall(0x547e70, s); ref<addr>(0x57c670) = slot; }
                        else thiscall(0x547e70, s);
                        break;
                    case 12: thiscall(0x547fd0, s); break;
                    case 13: thiscall(0x548040, s, {arg(below(53) - 1)}); break;
                    case 14: thiscall(0x548070, s, {arg(below(10))}); break;
                    case 15: { const int b = below(40); thiscall(0x5480c0, s, {arg(b == 36 ? 28 : b), arg(below(9) - 1)}); break; } // 36 reads behind the table
                    case 16: case 17: case 18: thiscall(0x548210, s, {r, kind % 4 ? 37 + kind % 15 : kind % 52}); break;
                    case 19: thiscall(0x5482e0, s, {kind % 52}); break;
                    case 20: { const auto shown = game.shown_map(); if (flag) game.shown_map() = &map; thiscall(0x548300, s, {kind % 52}); game.shown_map() = shown; break; }
                    case 21: if (r) thiscall(0x5483d0, s, {r}); break;
                    case 22: if (r) thiscall(0x548430, s, {r}); break;
                    case 23: if (r) thiscall(0x548480, s, {r}); break;
                    case 24: thiscall(0x5484b0, s); break;
                    case 25: thiscall(0x548510, s); break;
                    case 26: thiscall(0x548570, s, {arg(below(4))}); break;
                    case 27: case 28: case 29: case 30: case 31: case 32: {
                        if (me.alarm_left() > 5) me.alarm_left() = 0;       // its music has a random name in the original
                        const int hour = below(24);
                        for (int i = 0; i < below(40); ++i) if (me.alarm_left() == 0) thiscall(0x548780, s, {arg(hour), arg(i * 5 % 70)});
                        break;
                    }
                    case 33: thiscall(0x548a00, s); break;
                    case 34: thiscall(0x548d70, s); break;
                    case 35: thiscall(0x548d90, s); break;
                    case 36: thiscall(0x548db0, s); break;
                    case 37: thiscall(0x548e00, s, {arg(below(34) - 1)}); break;
                    case 38: if (kind % 9 == 0) ref<addr>(0x57c670) = 0; thiscall(0x548ed0, s); ref<addr>(0x57c670) = slot; break;
                    case 39: thiscall(0x549070, s, {arg(below(12) - 1), flag}); break;
                    case 40: thiscall(0x549170, s); break;
                    case 41: thiscall(0x5491c0, s, {arg(below(12) - 1), flag, uint32_t(kind % 5 != 0)}); break;
                    case 42: thiscall(0x549970, s, {r, arg(below(48)), arg(below(18)), flag}); break;
                    case 43: thiscall(0x5499b0, s, {arg(below(48)), flag}); break;
                    case 44: for (int i = 0; i < 5; ++i) thiscall(0x5499f0, s, {arg(below(36)), arg(below(18)), flag}); break;
                    case 45:
                        thiscall(0x549e80, s, {arg(below(12))});
                        thiscall(0x549f50, s, {arg(below(31)), flag});
                        thiscall(0x54a2a0, s, {arg(below(24))});
                        thiscall(0x54a490, s, {arg(below(14))});
                        break;
                    }
                }
            });
            if (HasFailure()) return;
        }
        std::cout << lines << " requests to the sound output compared\n";
        EXPECT_GT(lines, 10'000u);
    });
}

// Problems of the restaurants, one after the other.
TEST_F(SoundCompare, Advice) {
    load("third-quarter.piz");
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        const Installed native(install);
        for (int problem = 0; problem < 10; ++problem) {
            expect_same(native, "problem " + std::to_string(problem), [&] {
                sim::Sound& me = sound();
                me.device() = original_engine();
                me.on() = true;
                me.statement_stream() = 0;
                me.volume(sim::Volume::Speech) = 4000;
                sim::Company& own = *sim::game().company(sim::game().own_company());
                sim::game().clock().hour = 8;
                for (int i = 0; i < own.restaurants().live; ++i) {
                    auto& r = *own.restaurants().at<sim::Restaurant>(i);
                    const bool here = i == own.restaurants().live - 1;
                    constexpr int kWarnings[] = {0, 2, 4, 0x20, 0x10, 0x3e, 1, 0, 0, 0};
                    r.warnings() = here ? kWarnings[problem] : 0;
                    r.sold_out_told() = here && problem == 7;
                    r.litter().count = r.litter().live = here && problem == 8 ? 31 : 0;
                }
                for (int i = 0; i < own.warehouses().live; ++i) ref<int32_t>(own.warehouses().find(i) + 0x30) = problem == 9 ? -1 : 1;
                thiscall(0x548ed0, ref<addr>(kSound));
            });
        }
        EXPECT_GT(lines, 6u);
    });
}

// The sounds are created, turned on, off and on again, and destroyed. The number of the output is an address in the original.
TEST_F(SoundCompare, TurnedOnAndOff) {
    on_guest([&] {
        static addr created;
        const Installed native([] {
            install();
            replace(kEngine, [](Call& c) { g_record.add("open"); ref<addr>(c.args[2]) = original_engine(); c.r.eax = 0; }, 0);
        });
        // The recorder has to be there for the original too.
        replace(kEngine, [](Call& c) { g_record.add("open"); ref<addr>(c.args[2]) = original_engine(); c.r.eax = 0; }, 0);
        for (const uint32_t seed : {0u, 5u, 9u, 123u}) {
            created = call(kNew, {kSoundBytes});
            CompareOptions o;
            o.ignore.emplace_back(created + 8, 4);
            expect_same(native, "seed " + std::to_string(seed), [&] {
                g_record.seed = seed;
                std::memset(ptr(created), int(seed), kSoundBytes);
                auto& options = ref<sim::SoundOptions>(0x575090);
                options.own_language = seed % 2;
                if (seed == 9) options = {1, true, {}, 20'000, 10'001, 0xffffffff};
                g_record.hash.add(uint32_t(thiscall(0x547030, created) == created));
                std::strcpy(ref<sim::Sound>(created).town(), seed % 3 ? "ber" : "");
                thiscall(0x5475a0, created, {1});
                thiscall(0x5475a0, created, {1});
                thiscall(0x548040, created, {3});
                thiscall(0x5475a0, created, {0});
                thiscall(0x5475a0, created, {0});
                thiscall(0x548040, created, {3});
                thiscall(0x5475a0, created, {1});
                thiscall(0x5471d0, created);
            }, o);
        }
        EXPECT_GT(lines, 400u);
    });
}
