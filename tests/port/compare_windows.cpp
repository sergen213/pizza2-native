#include "file_access.h"
#include "installed.h"
#include "port/windows.h"
#include "sim/city.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class WindowCompare : public Compare {};
// Makes a picture element. It copies a sprite record of 0x44 bytes from its own stack into the element and fills only part of it.
constexpr InnerFunction kPicture{0x531850, 0x10, 6};
size_t pictures(const sim::windows::Layout& l) {
    size_t n = 0;
    for (const sim::windows::Element& e : l.elements) n += std::holds_alternative<sim::windows::Frames>(e) ? size_t(std::get<sim::windows::Frames>(e).count) : std::holds_alternative<sim::windows::Picture>(e);
    return n;
}
} // namespace

// Every window is built by the original and from the native layout. Same memory means: same elements, in the same places, with the
// same pictures, fonts, texts and handlers.
TEST_F(WindowCompare, EveryWindowIsTheSame) {
    on_guest([] {
        skip_test_sprite();
        const guest::addr number = guest::alloc(4);
        size_t unset = 0;
        for (const port::WindowFunction& f : port::window_functions()) {
            if (f.window == sim::Window::HeadquartersScreen) continue;  // only exists in a running game
            const auto original = [&] { return guest::call(f.builder, {number}); };
            CompareOptions options;
            options.unset = {kPicture};
            ignore_file_access(options);
            const Comparison c = compare(original, [&] { return port::build_window(f.window, guest::ref<uint32_t>(number)); }, options);
            unset += c.unset_fields;
            EXPECT_TRUE(c) << "window " << int(f.window) << std::hex << ", original " << f.builder << ": " << c;
            EXPECT_GT(c.original_result, 0x10000u) << "no window " << int(f.window);
            EXPECT_LE(c.unset_fields, 100 + 40 * pictures(sim::layout_of(f.window))) << "too much is unset to prove anything, window " << int(f.window);
        }
        std::cout << unset << " fields ignored\n";
    });
}

// Two windows show pictures of a town: the one that is played, or the one of the mission.
TEST_F(WindowCompare, WindowsOfEveryTown) {
    ASSERT_NO_FATAL_FAILURE(load("third-quarter.piz"));
    on_guest([] {
        skip_test_sprite();
        using guest::ref;
        const sim::Locked windows(ref<sim::Lock>(ref<guest::addr>(ref<guest::addr>(0x57c5e0) + 0x1c8))), figures(sim::game().figures_lock()), drawing(sim::game().drawing_lock()), lists(sim::host().list_lock());
        const guest::addr number = guest::alloc(4), name = guest::alloc(16);
        const auto check = [&](sim::Window w, const char* town) {
            const port::WindowFunction& f = port::window_functions()[size_t(w)];
            const auto original = [&] { return guest::call(f.builder, {number}); };
            CompareOptions options;
            options.unset = {kPicture};
            ignore_file_access(options);
            const Comparison c = compare(original, [&] { return port::build_window(f.window, ref<uint32_t>(number)); }, options);
            EXPECT_TRUE(c) << town << ", window " << int(w) << ": " << c;
            EXPECT_GT(c.original_result, 0x10000u) << town;
            EXPECT_LE(c.unset_fields, 100 + 40 * pictures(sim::layout_of(w)));
        };
        constexpr const char* kTowns[] = {"ber", "lon", "mad", "mos", "par", "rio", "rom", "syd", "tok", "yor"};
        char* const played = sim::game().played_city().file().short_name;
        const std::string before = played;
        for (const char* town : kTowns) {
            std::strcpy(played, town);                  // the window only looks at the name
            check(sim::Window::HeadquartersScreen, town);
        }
        std::strcpy(played, before.c_str());
        auto& towns = ref<sim::List>(0x57c590);
        auto& mission = ref<int32_t>(0x57bb40);
        const int32_t mission_before = mission;
        for (const char* town : kTowns) {
            std::strcpy(guest::ptr<char>(name), town);
            const int32_t id = guest::thiscall(0x4014b0, 0x57c590, {name});
            mission = id;
            check(sim::Window::MissionBriefing, town);
            towns.remove(id);
        }
        mission = mission_before;
    });
}
