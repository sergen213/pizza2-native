#include "installed.h"
#include "port/recipes.h"
#include "sim/archives.h"
#include "sim/texts.h"
#include "sim/timers.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ptr, guest::ref, guest::thiscall, guest::to_guest, guest::call;
constexpr addr kNew = 0x54e221, kTimeGetTime = 0x55c294, kWaitForSingleObject = 0x55c090;
constexpr uint32_t kArchivesBytes = sizeof(sim::Archives);
uint32_t random(uint32_t n) { return call(0x4034b0, {n}); }

// ---- time that only waiting moves
uint32_t g_now;
std::vector<uint32_t> g_log;
addr g_timers;
void now(guest::Call& c) { c.r.eax = g_now += 3; }
void wait(guest::Call& c) { g_log.push_back(c.args[1]); g_now += c.args[1] + g_log.size() % 5; c.r.eax = 0x102; }
void timer_function(guest::Call& c) {
    auto& t = ref<sim::Timers>(g_timers);
    const uint32_t which = c.args[0];
    g_log.push_back(1000 + which);
    g_now += which * 7;                                         // some take long
    if (which == 2 && g_log.size() % 11 == 0) thiscall(0x403bb0, g_timers, {5});
    if (which == 3) thiscall(0x403b60, g_timers, {0});
    if (g_log.size() > 400) t.stop = 1;
    c.r.eax = which != 4 || g_log.size() < 60;                  // the fourth ends itself
}

class SystemCompare : public Compare {
protected:
    addr buffer = 0;                                            // guest memory for names and data
    void SetUp() override { Compare::SetUp(); if (!IsSkipped()) buffer = guest::alloc(0x8000); }
    static void install() {
        port::set_system_ports();
        port::game_ms = [] { return call(ref<addr>(kTimeGetTime)); };
        port::wait_game_ms = [](uint32_t event, uint32_t ms) { call(ref<addr>(kWaitForSingleObject), {event, ms}); };
        install_all(port::system_functions());
    }
    addr text(const std::string& s, uint32_t at = 0) { std::strcpy(ptr<char>(buffer + at), s.c_str()); return buffer + at; }
};
} // namespace

TEST_F(SystemCompare, Locks) {
    on_guest([&] {
        const Installed native(install);
        const addr lock = buffer, name = text("a name", 0x100);
        for (const addr n : {addr(0), name}) {
            const Comparison c = native.compare([&] {
                std::memset(ptr(lock), 0x5a, sizeof(sim::Lock));
                Hash h;
                h.add(thiscall(0x401280, lock, {n}));
                for (int i = 0; i < 3; ++i) thiscall(0x401320, lock);
                h.add_bytes(ptr(lock), sizeof(sim::Lock));
                for (int i = 0; i < 3; ++i) thiscall(0x401340, lock);
                ref<uint32_t>(lock) = 0;
                thiscall(0x401300, lock);
                return h.value();
            });
            EXPECT_TRUE(c) << c;
        }
    });
}
// Too small to be installed: original code keeps these two, and native code calls its own.
TEST_F(SystemCompare, EnterAndLeaveLocks) {
    on_guest([&] {
        const Installed native(install);
        const addr lock = buffer;
        enum class Way { Original, Native, Nothing };
        const auto run = [&](Way way) {
            std::memset(ptr(lock), 0x5a, sizeof(sim::Lock));
            thiscall(0x401280, lock, {0});
            auto& l = ref<sim::Lock>(lock);
            l.owner = 7;
            l.depth = 5;
            Hash h;
            for (const bool enters : {true, true, false, true, false, false}) {
                if (way == Way::Original) thiscall(enters ? 0x401320 : 0x401340, lock);
                else if (way == Way::Native) enters ? l.enter() : l.leave();
                h.add_bytes(&l, sizeof l);
            }
            return h.value();
        };
        const Comparison c = compare([&] { return run(Way::Original); }, [&] { return run(Way::Native); });
        EXPECT_TRUE(c) << c;
        EXPECT_EQ(compare([&] { return run(Way::Original); }, [&] { return run(Way::Nothing); }).outcome, Comparison::Outcome::Different);
    });
}
TEST_F(SystemCompare, Files) {
    on_guest([&] {
        const Installed native(install);
        for (const addr slot : {0x57c5d8u, 0x57c5dcu}) for (const int files_first : {0, 1}) {
            const addr archives = ref<addr>(slot);
            int opened = 0;
            const auto run = [&] {
                Hash h;
                ref<sim::Archives>(archives).files_first = files_first;
                auto& cursor = ref<sim::Archives::Cursor>(buffer + 0x1000);
                uint32_t files = 0;
                std::vector<addr> left_open;
                for (uint32_t more = (thiscall(0x401f60, archives, {buffer + 0x1000}), 1); more; more = thiscall(0x401f90, archives, {buffer + 0x1000})) {
                    h.add_bytes(cursor.name, std::strlen(cursor.name));
                    h.add_bytes(cursor.entry, sizeof cursor.entry);
                    if (files++ % 23) continue;
                    // Two at a time, so that both have to find their place again.
                    std::string name = std::strrchr(cursor.name, '\\') ? std::strrchr(cursor.name, '\\') + 1 : cursor.name; // the directory follows from the type
                    const std::string same = name;
                    for (size_t i = 0; i < name.size(); i += 3) name[i] = char(std::toupper(name[i]));
                    const addr a = thiscall(0x402290, archives, {text(name), 1}), b = thiscall(0x402290, archives, {text(same, 300), 0});
                    h.add(a); h.add(b);
                    if (!a || !b) continue;
                    ++opened;
                    h.add(thiscall(0x4029d0, archives, {a}));
                    for (int part = 0; part < 4; ++part) {
                        const addr from = part % 2 ? b : a;
                        const uint32_t got = thiscall(0x402750, archives, {buffer + 0x2000, part == 3 ? 0x4000u : 100u + files % 50, from});
                        h.add(got);
                        h.add_bytes(ptr(buffer + 0x2000), got);
                        const uint32_t length = thiscall(0x402840, archives, {buffer + 0x2000, uint32_t(part * 40), a});
                        h.add(length);
                        h.add_bytes(ptr(buffer + 0x2000), std::strlen(ptr<char>(buffer + 0x2000)));
                    }
                    thiscall(0x402990, archives, {a});
                    if (files % 2) thiscall(0x402990, archives, {b});
                    else left_open.push_back(b);              // until all places are used up
                }
                for (const addr f : left_open) thiscall(0x402990, archives, {f});
                h.add(files);
                return h.value();
            };
            const Comparison c = native.compare(run);
            EXPECT_TRUE(c) << slot << " " << files_first << ": " << c;
            opened = 0;
            run();
            EXPECT_GE(opened, 15) << slot;
        }
    });
}

TEST_F(SystemCompare, Archives) {
    on_guest([&] {
        const Installed native(install);
        const std::string game_dir = std::getenv("PC2_GAME_DIR");
        std::string known;                                      // a file on the disk, in the game's directory
        for (const auto& e : std::filesystem::directory_iterator(game_dir)) if (e.path().extension() == ".txt") known = e.path().filename();
        ASSERT_FALSE(known.empty());
        const Comparison c = native.compare([&] {
            Hash h;
            const addr archives = call(kNew, {kArchivesBytes});
            std::memset(ptr(archives), 0, kArchivesBytes);
            thiscall(0x401970, archives);
            const auto open = [&](const std::string& name) { const addr f = thiscall(0x402290, archives, {text(name), 0}); h.add(f); if (f) { h.add(thiscall(0x4029d0, archives, {f})); h.add(thiscall(0x402840, archives, {buffer + 0x2000, 80, f})); thiscall(0x402990, archives, {f}); } return f; };
            for (const auto& [directory, extension] : {std::pair{"Sprites", "SPR"}, {"Daten\\", "ini"}, {"Fonts/", "fnt"}, {"Pictures", "Tga"}, {"Other", "spr"}, {"x\xc4y", "\xd6l"}}) thiscall(0x4029e0, archives, {text(directory), text(extension, 100)});
            for (const char* e : {"spr", "Spr", "", "txt", "\xd6L", "\xf6l"}) h.add(thiscall(0x402ad0, archives, {text(e)}));
            for (const char* n : {"a.spr", "a/b/C.SPR", "c:/x/Y.spr", "none", "two.dots.ini", "end.", ".fnt", "long.0123456789012345678901234567890123456789012345678901234567890123456789", "UML\xc4.\xd6L"}) {
                std::memset(ptr(buffer + 0x3000), 0, 260);
                thiscall(0x402b80, archives, {text(n), buffer + 0x3000});
                h.add_bytes(ptr(buffer + 0x3000), 260);
            }
            open(known);
            for (const char* pak : {"Resources\\main.pak", "Resources\\update.pak", "nothing.pak"}) h.add(thiscall(0x401af0, archives, {text(pak)}));
            h.add(thiscall(0x401af0, archives, {text(known)}));   // is no archive
            for (const char* resource : {"SpriteResource", "Nothing"}) h.add(thiscall(0x401cf0, archives, {text(resource)}));
            open(known);
            open("berlin.ini");
            open("Ber.ini");
            for (const char* n : {"Ber.ini", "nothing.ini"}) h.add(thiscall(0x4025e0, archives, {text(n)}));
            ref<sim::Archives>(archives).files_first = 0;
            open(known);
            for (const std::string& n : {std::string("Ber.ini"), known, std::string("nothing.ini")}) h.add(thiscall(0x4025e0, archives, {text(n)}));
            h.add(uint32_t(ref<sim::Archives>(archives).count));
            thiscall(0x401a20, archives);
            return h.value();
        });
        EXPECT_TRUE(c) << c;
        const addr archives = call(kNew, {kArchivesBytes});
        thiscall(0x401970, archives);
        for (const char* pak : {"Resources\\main.pak", "Resources\\update.pak"}) EXPECT_TRUE(thiscall(0x401af0, archives, {text(pak)})) << pak;
        EXPECT_TRUE(thiscall(0x401cf0, archives, {text("SpriteResource")}));
    });
}

TEST_F(SystemCompare, NewTimers) {
    replace(0x54f167, [](guest::Call& c) { g_log.insert(g_log.end(), {c.args[0], c.args[1], c.args[2]}); c.r.eax = 1; }, 0);    // instead of a thread
    on_guest([&] {
        const Installed native(install);
        const auto run = [&] {
            const addr timers = call(kNew, {sizeof(sim::Timers)});
            std::memset(ptr(timers), 0x5a, sizeof(sim::Timers));
            Hash h;
            h.add(thiscall(0x4039d0, timers));
            for (const uint32_t v : g_log) h.add(v);
            h.add(uint32_t(g_log.size()));
            h.add(call(ref<addr>(kWaitForSingleObject), {ref<sim::Timers>(timers).event, 0}));      // nobody has set it
            return h.value();
        };
        const Comparison c = native.compare(run);
        EXPECT_TRUE(c) << c;
        EXPECT_FALSE(native.compare_with_nothing(run));
    });
}
TEST_F(SystemCompare, Timers) {
    const addr function = guest::make_thunk("timer", timer_function, 0), clock = guest::make_thunk("now", now, 0), waiting = guest::make_thunk("wait", wait, 8);
    on_guest([&] {
        const Installed native(install);
        for (const uint32_t start : {1000u, 0xffffff00u}) {
            const Comparison c = native.compare([&] {
                ref<addr>(kTimeGetTime) = clock;
                ref<addr>(kWaitForSingleObject) = waiting;
                g_now = start;
                Hash h;
                auto& t = ref<sim::Timers>(g_timers = call(kNew, {sizeof(sim::Timers)}));
                std::memset(ptr(g_timers), 0, sizeof t);
                thiscall(0x401280, g_timers + 0x10, {0});       // without the thread
                const int32_t periods[] = {83, 10, 0, 40, 250, 33, -5, 1000, 7};
                for (uint32_t i = 0; i < 9; ++i) {
                    h.add(thiscall(0x403ac0, g_timers, {function, uint32_t(periods[i]), i}));
                    if (i == 4) t.first->left = -400;
                }
                h.add(thiscall(0x403b60, g_timers, {99}));
                h.add(thiscall(0x403b60, g_timers, {3}));
                h.add(thiscall(0x403b90, g_timers, {4}));
                h.add(thiscall(0x403bb0, g_timers, {6}));
                h.add(thiscall(0x403bb0, g_timers, {6}));
                thiscall(0x403c50, g_timers);
                for (const uint32_t entry : g_log) h.add(entry);
                h.add(uint32_t(g_log.size()));
                h.add(uint32_t(t.stopped));
                thiscall(0x403a60, g_timers);
                return h.value();
            });
            EXPECT_TRUE(c) << c;
        }
        // The whole life with its thread, natively: a timer runs, and the end waits for the thread.
        native.use();
        port::game_ms = [] { return g_now += 10; };
        port::wait_game_ms = [](uint32_t, uint32_t) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
        static std::atomic<int> turns;
        const addr count = guest::make_thunk("count", [](guest::Call& c) { ++turns; c.r.eax = 1; }, 0);
        const addr timers = thiscall(0x4039d0, call(kNew, {sizeof(sim::Timers)}));
        thiscall(0x403ac0, timers, {count, 20, 0});
        for (int i = 0; i < 2000 && turns < 5; ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
        EXPECT_GE(turns, 5);
        thiscall(0x403a60, timers);
        EXPECT_EQ(ref<sim::Timers>(timers).stopped, 1);
    });
}

TEST_F(SystemCompare, Texts) {
    on_guest([&] {
        const Installed native(install);
        const Comparison c = native.compare([&] {
            Hash h;
            seed(8);
            constexpr char kLetters[] = "abAB\xc4\xe4\xd6\xf6\xdc\xfcoOuU\xdf 1[@`{";
            const addr a = text(""), b = buffer + 100;
            ref<addr>(buffer + 200) = a; ref<addr>(buffer + 204) = b;
            for (int round = 0; round < 4000; ++round) {
                for (const addr to : {a, b}) { const uint32_t n = random(4); for (uint32_t i = 0; i < n; ++i) ref<char>(to + i) = kLetters[random(sizeof kLetters - 1)]; ref<char>(to + n) = 0; }
                h.add(call(0x403880, {buffer + 200, buffer + 204}));
            }
            const auto& texts = ref<sim::Texts>(0x580ad0);
            h.add(uint32_t(texts.count));
            for (int i = 0; i < texts.count; i += 97) {
                const uint32_t t = to_guest(texts.all[i].get());
                h.add(call(0x514660, {t}));
                h.add(call(0x514660, {t + 1}));
                call(0x514690, {buffer + 300, t, 5});
                call(0x514690, {buffer + 400, t, 0});
                h.add_bytes(ptr(buffer + 300), 20);
            }
            const addr e = thiscall(0x403300, call(kNew, {0x58}), {text("Entry"), 7, 9}), f = thiscall(0x403370, call(kNew, {0x58}), {text("Entry 2"), 8});
            thiscall(0x4033c0, e, {text("second")}); thiscall(0x4033c0, e, {text("another")}); thiscall(0x403420, e, {text("third")}); thiscall(0x403420, f, {text("")});
            thiscall(0x403480, f);
            for (uint32_t n = 0; n < 40; ++n) h.add(call(0x4034b0, {n}));
            return h.value();
        });
        EXPECT_TRUE(c) << c;
        EXPECT_GT(ref<int32_t>(0x580ad0), 1000);
    });
}
