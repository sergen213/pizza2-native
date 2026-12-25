#include "installed.h"
#include "sound_recorder.h"
#include <random>
#include "port/screen_parts.h"
#include "sim/archives.h"
#include "sim/city.h"
#include "sim/employee.h"
#include "sim/messages.h"
#include "sim/number_display.h"
#include "sim/portraits.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::Call, guest::ptr, guest::ref, guest::thiscall, guest::call, guest::to_guest;
constexpr addr kSound = 0x57ba0c, kMenu = 0x57c5e0, kMessages = 0x304, kNumberDisplay = 0x2d9c, kPortraits = 0x57c5ec;

class ScreenPartsCompare : public Compare {
protected:
    static void install() {
        sim::set_sound_ports(g_ports);
        port::connect_screen_parts();
        install_all(port::screen_part_functions());
    }
    // A window like those of the game, with nothing on it.
    static addr open_window() {
        const addr skin = guest::alloc(32);
        std::strcpy(ptr<char>(skin), "clipsprite.spr");
        const uint32_t number = thiscall(0x523bb0, ref<addr>(kMenu), {0, 0, skin, guest::make_thunk("events", [](Call&) {}, 0)});
        const addr w = thiscall(0x528040, ref<addr>(kMenu), {number, 0});
        thiscall(0x523d60, ref<addr>(kMenu), {number});
        return w;
    }
    static uint32_t text(const char* s) { const addr a = guest::alloc(uint32_t(std::strlen(s) + 1)); std::strcpy(ptr<char>(a), s); return a; }
};
} // namespace

// Letters come, are read, thrown away, hidden, shown, moved and saved, in the city of a running game.
TEST_F(ScreenPartsCompare, Messages) {
    load("third-quarter.piz");
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        original_engine();
        replace(Stream::kWrite, Stream::write, 8);
        replace(Stream::kRead, Stream::read, 8);
        const Installed native(install);
        auto& game = sim::game();
        const addr window = open_window(), number = guest::alloc(4), title = text("Rats in the kitchen!"), format = text("%s has %d guests. This text is long enough for two lines, or even for three."),
                   name = text("The branch"), long_title = text("A title that does not fit into the sixty-four letters which the original has for it"), empty = text("");
        auto& buildings = game.city(game.current_city())->buildings();
        const uint32_t buildings_count = uint32_t(buildings.live);
        ASSERT_GT(buildings_count, 10u);
        size_t most = 0;
        for (uint32_t seed = 1; seed <= 60; ++seed) {
            const addr created = guest::alloc(0x38);
            const Comparison c = native.compare([&] {
                std::mt19937 random(seed);
                const auto below = [&](uint32_t n) { return uint32_t(random() % n); };
                g_record.seed = seed;
                ref<addr>(ref<addr>(kSound) + 8) = original_engine();
                Hash hash;
                addr m = to_guest(&game) + kMessages;
                if (seed % 2) { hash.add(uint32_t(thiscall(0x54a880, created) == created)); m = created; }
                auto& messages = ref<sim::Messages>(m);
                if (seed % 3) { thiscall(0x54afb0, m, {0}); hash.add(thiscall(0x54adc0, m, {window, 7000})); }
                const auto item = [&] { return below(4) ? below(12) : messages.all().live ? uint32_t(messages.all().ids[below(uint32_t(messages.all().live))]) : 100'003; };
                const auto where = [&]() -> uint32_t { return below(3) ? buildings.find(int32_t(below(buildings_count))) : 0; };
                const auto result = [&](uint32_t at) { hash.add(at ? ref<uint32_t>(at + 0x2c) : 1); hash.add(at); };
                for (int step = 0; step < 150; ++step) {
                    switch (below(20)) {
                    case 0: case 1: case 2: case 3: call(0x54a980, {m, below(34) - 1, below(6), below(100), below(100), where(), below(2) ? title : long_title, format, name, below(5000)}); break;
                    case 4: call(0x54aa10, {m, below(34) - 1, below(6), below(100), below(100), where(), title, format, name, below(5000)}); break;
                    case 5: hash.add(thiscall(0x54aaa0, m, {below(34) - 1, below(6), 1, 2, where(), uint32_t(below(4) == 0), empty, below(2) ? empty : title})); break;
                    case 6: hash.add(thiscall(0x54acc0, m, {item(), below(2)})); break;
                    case 7: case 8: case 9: case 10:
                        for (int32_t i = 0; i < messages.all().live; ++i) { // as the elements do for every picture
                            auto& one = *messages.all().at<sim::Message>(i);
                            const addr e = one.element == -1 ? 0 : thiscall(0x5313d0, messages.window(), {uint32_t(one.element)});
                            if (e && one.owner.value == m) call(0x54a960, {e, below(700), to_guest(&one)});
                        }
                        break;
                    case 11: case 12: thiscall(0x54ae60, m, {item()}); break;
                    case 13: ref<int32_t>(number) = -7; result(thiscall(0x54b110, m, {7000 + below(10), number})); hash.add(ref<uint32_t>(number)); break;
                    case 14: thiscall(0x54b2c0, m, {item(), below(4)}); break;
                    case 15: result(thiscall(0x54b2e0, m, {below(4)})); break;
                    case 16: result(thiscall(0x54b320, m, {below(4), where()})); break;
                    case 17: thiscall(0x54afb0, m, {below(2)}); break;
                    case 18: hash.add(thiscall(0x54adc0, m, {window, 7000})); break;
                    case 19:
                        if (below(3)) break;
                        if (below(2)) { thiscall(0x54ad80, m); break; }
                        // Only when it is hidden: the original keeps the elements of shown letters in the file.
                        thiscall(0x54afb0, m, {1});
                        Stream::bytes.clear(); Stream::read_at = 0;
                        thiscall(0x54b1b0, m, {number});
                        hash.add_bytes(Stream::bytes.data(), Stream::bytes.size());
                        thiscall(0x54b230, m, {number});
                        hash.add(uint32_t(Stream::read_at));
                        break;
                    }
                    most = std::max(most, size_t(messages.all().live));
                }
                if (m == created) {
                    thiscall(0x54afb0, m, {1});
                    if (seed % 4 == 1) thiscall(0x54a8e0, m);
                    else { const addr on_heap = call(0x54e221, {0x38}); std::memcpy(ptr(on_heap), ptr(m), 0x38); hash.add(thiscall(0x54a8c0, on_heap, {1})); }
                }
                hash.add(g_record.hash.value());
                return hash.value();
            });
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
        }
    });
}

// Faces of everybody who can be hired, in a picture that all windows share and then in the window's own.
TEST_F(ScreenPartsCompare, Portraits) {
    load("third-quarter.piz");
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        const Installed native(install);
        const addr window = open_window(), object = guest::alloc(0xe4), file = text("PizzaImages\\HEAD_M_00.spr"), portraits = ref<addr>(kPortraits);
        const Comparison made = native.compare([&] {
            Hash hash;
            hash.add(uint32_t(thiscall(0x54b460, object, {ref<addr>(0x57c5c8), ref<addr>(0x57c5d8)}) == object));
            for (uint32_t at = 0x18; at < 0xe4; at += 0x1c) hash.add(ref<uint32_t>(object + at));
            const addr on_heap = call(0x54e221, {0xe4});
            std::memcpy(ptr(on_heap), ptr(object), 0xe4);
            if (hash.value() % 2) thiscall(0x54b640, object); else thiscall(0x54b620, on_heap, {1});
            return hash.value();
        });
        EXPECT_TRUE(made) << made;
        const Comparison deleted = native.compare([&] {
            const addr on_heap = thiscall(0x54b460, call(0x54e221, {0xe4}), {ref<addr>(0x57c5c8), ref<addr>(0x57c5d8)});
            return thiscall(0x54b620, on_heap, {1});
        });
        EXPECT_TRUE(deleted) << deleted;
        EXPECT_GT(ref<sim::Portraits>(portraits).pictures(sim::Portraits::Head, true).live, 1);
        const sim::List& staff = sim::game().staff();
        ASSERT_GT(staff.live, 40);
        for (int32_t first = 0; first < 40; first += 4) {
            const std::function<uint32_t()> run = [&] {
                Hash hash;
                thiscall(0x531850, window, {50, 10, 10, file});
                for (int32_t i = first; i < first + 4; ++i) hash.add(call(0x54bb00, {window, uint32_t(i % 4 == 3 ? 51 : 50), staff.find(i)}));
                hash.add(call(0x54b970, {window, 50, uint32_t(first % 8 == 0), uint32_t(first), 3, 999, uint32_t(first / 4)})); // some do not exist
                const addr record = thiscall(0x5319a0, window, {50}), sprite = ref<addr>(record + 0x40);
                hash.add_bytes(ptr(ref<addr>(sprite + 0x2c)), size_t(ref<int16_t>(sprite + 6)) * size_t(ref<int16_t>(sprite + 8)));
                return hash.value();
            };
            // The original leaves fields of the new picture unset. Other threads of the game use the heap between these two steps; when the
            // picture has moved because of that, both are done again.
            Comparison c;
            for (int attempt = 0; attempt < 5 && !c; ++attempt) {
                CompareOptions o;
                o.ignore = unset_fields(run, {{0x5317b0, 0x14, 7}, {0x531850, 0x10, 6}});
                EXPECT_LE(o.ignore.size(), 2u * 16) << "one picture, with two patterns";
                c = native.compare(run, o);
            }
            EXPECT_TRUE(c) << first << ": " << c;
        }
    });
}

// The wheels turn from number to number, also when they still turn, at every speed of the program.
TEST_F(ScreenPartsCompare, Numbers) {
    load("third-quarter.piz");
    if (IsSkipped() || HasFatalFailure()) return;
    on_guest([&] {
        const Installed native(install);
        const addr window = open_window(), live = ref<addr>(to_guest(&sim::game()) + kNumberDisplay);
        const addr made = guest::alloc(sizeof(sim::NumberDisplay)), name = text("numbdnew"), red = text("numbdnewred");
        for (const uint32_t menu = ref<addr>(kMenu); const bool negative : {false, true}) {
            const Comparison c = native.compare([&] {
                const uint32_t same = thiscall(0x54bb30, made, {menu, negative ? red : name, negative ? name : red}) == made;
                if (negative) thiscall(0x54bcf0, made);
                thiscall(0x54bc90, made);
                return same;
            });
            EXPECT_TRUE(c) << c;
        }
        for (uint32_t seed = 1; seed <= 60; ++seed) {
            const Comparison c = native.compare([&] {
                std::mt19937_64 random(seed);
                auto& d = ref<sim::NumberDisplay>(live);
                Hash hash;
                thiscall(0x531c60, window, {60, 5, 5, 108, 16, 16});
                if (seed % 5) thiscall(0x54bcc0, live, {window, 60}); else thiscall(0x54bcf0, live);
                int64_t value = 0;
                for (int step = 0; step < 60; ++step) {
                    if (step % (1 + seed % 11) == 0) {
                        const int64_t change = int64_t(random() % 2 ? random() % 2'000 : random() % 900'000'000);
                        switch (random() % 6) {
                        case 0: value = change; break;
                        case 1: value = -change; break;
                        case 2: value = -value; break;
                        case 3: value = int64_t(random() % 40'000'000'000) - 20'000'000'000; break;
                        default: value += random() % 2 ? change : -change; break;
                        }
                        const uint32_t roll = random() % 5 != 0;
                        if (random() % 4) thiscall(0x54bf70, live, {uint32_t(value), uint32_t(uint64_t(value) >> 32), roll});
                        else { const uint64_t v = std::bit_cast<uint64_t>(double(value) + 0.75); thiscall(0x54bf50, live, {uint32_t(v), uint32_t(v >> 32), roll}); }
                    }
                    if (!d.canvas) continue;
                    if (d.last_step) d.last_step -= uint32_t(random() % (seed % 3 == 0 ? 400 : 60)); // the time stands still in the copies
                    hash.add(call(0x54bd00, {d.canvas, live}) & 1);
                    for (const auto& digit : d.digits) { hash.add(port::bits(digit.position)); hash.add(uint32_t(digit.step)); }
                }
                return hash.value();
            });
            EXPECT_TRUE(c) << "seed " << seed << ": " << c;
        }
    });
}

TEST_F(ScreenPartsCompare, PositionInFile) {
    on_guest([&] {
        const Installed native(install);
        const addr file = guest::alloc(sizeof(sim::OpenFile));
        for (const uint32_t from : {0u, 1u, 2u, 3u}) for (const int32_t by : {0, 1, 99, 100, 101, -1, -50, -101}) for (const uint32_t at : {0u, 50u, 100u}) {
            const Comparison c = native.compare([&] {
                ref<sim::OpenFile>(file).bytes = 100;
                ref<sim::OpenFile>(file).position = at;
                call(0x540000, {uint32_t(by), file, from});
                return ref<sim::OpenFile>(file).position;
            });
            EXPECT_TRUE(c) << from << ' ' << by << ' ' << at << ": " << c;
        }
    });
}
