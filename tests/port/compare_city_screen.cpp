// Symbols on the small map, clicks into a city, steps of people and cars, tabs, the worth of furniture and corners of the view, on saved games.
#include "installed.h"
#include <algorithm>
#include <set>
#include "port/city_screen.h"
#include "port/port.h"
#include "port/recipes.h"
#include "sim/city.h"
#include "sim/company.h"
#include "sim/furniture.h"
#include "sim/game.h"
#include "sim/gui_window.h"
#include "sim/items.h"
#include "sim/player.h"
#include "sim/restaurant.h"

using namespace pc2;
using namespace pc2::live;
using guest::addr, guest::call, guest::ptr, guest::ref, guest::thiscall, guest::to_guest;
using sim::items;
namespace {
sim::City& city() { return sim::game().played_city(); }
addr game_at() { return to_guest(&sim::game()); }
uint32_t arg(int32_t v) { return uint32_t(v); }

// Nobody is in the middle of a step while this exists, and nobody begins one. See compare_city_life.cpp.
struct NoStep {
    sim::Lock& lock = sim::game().rivals_lock();
    NoStep() {
        for (;; Game::pause(1)) {
            lock.enter();
            if (!ref<int32_t>(game_at() + 0x24c) && !ref<int32_t>(game_at() + 0x250)) break;
            lock.leave();
        }
    }
    ~NoStep() { lock.leave(); }
    NoStep(const NoStep&) = delete;
};
constexpr addr kCorners[] = {0x4eda60, 0x4edaf0};
void install() {
    port::set_system_ports();
    port::set_building_ports();
    port::set_city_ports();
    for (const port::Replacement& f : port::city_screen_functions()) {
        if (std::ranges::contains(kCorners, f.function)) guest::hook(f.function, f.name, f.handler, f.arg_bytes, 5);
        else port::replace(f.function, f.name, f.expected, f.handler, f.arg_bytes);
    }
}
class CityScreen : public Compare, public testing::WithParamInterface<const char*> {
protected:
    void SetUp() override {
        Compare::SetUp();
        if (IsSkipped() || HasFatalFailure()) return;
        load(GetParam());
        // The wide view has its own functions here.
        constexpr uint8_t kLeft[] = {0x56, 0x8b, 0x74, 0x24, 0x08}, kRight[] = {0x53, 0x8b, 0x5c, 0x24, 0x08};
        std::memcpy(ptr(kCorners[0]), kLeft, sizeof kLeft);
        std::memcpy(ptr(kCorners[1]), kRight, sizeof kRight);
    }
    static Comparison same(const std::string& what, const std::function<uint32_t()>& calls, CompareOptions options = {}) {
        static const Installed native(install);
        // What sorts lists in the original, and how often the locks of lists and of the heap were taken.
        options.ignore.insert(options.ignore.end(), {{0x57df98, 20}, {0x57dfb8, 4}, {0x579b04, 8}, {0x585798, 8}});
        const Comparison c = native.compare(calls, options);
        EXPECT_TRUE(c) << what << ": " << c;
        return c;
    }
};
std::string name_of(const testing::TestParamInfo<const char*>& i) {
    std::string s(i.param, std::strlen(i.param) - 4);
    std::ranges::replace(s, '-', '_');
    return s;
}
INSTANTIATE_TEST_SUITE_P(Saves, CityScreen, testing::Values("third-quarter.piz", "one-restaurant.piz", "campaign-london.piz"), name_of);
} // namespace

TEST_P(CityScreen, SymbolsOnTheSmallMap) {
    on_guest([] {
        const NoStep now;
        constexpr addr kAnyWindow = 0x46d7d0;           // builds a message; the symbols can lie on every window
        const addr number = guest::alloc(4);
        const auto run = [&](bool all_types, bool removes) {
            return [=] {
                const addr window = call(kAnyWindow, {number});
                sim::game().small_map_number() = ref<int32_t>(number);
                int32_t type = 0;
                for (sim::Building* b : items<sim::Building>(city().buildings())) {
                    if (all_types) {                    // every type, with and without an owner, under construction, and without a door
                        if (++type > 400) break;
                        b->next_type() = sim::BuildingType(type % 36);
                        if (b->type() != sim::BuildingType::Restaurant) b->type() = type % 5 == 0 ? sim::BuildingType::BuildingSite : sim::BuildingType((type / 2) % 36 == 15 ? 16 : (type / 2) % 36);
                        if (type % 41 == 0) b->door() = -1;
                    }
                    thiscall(0x4d2600, to_guest(b));
                    if (type % 3 == 1) thiscall(0x4d2600, to_guest(b));  // again: the old one goes away
                    if (removes) thiscall(0x4d28b0, to_guest(b));
                }
                return uint32_t(ref<sim::gui::Window>(window).count);
            };
        };
        const sim::Locked windows(ref<sim::Lock>(ref<addr>(ref<addr>(0x57c5e0) + 0x1c8)));
        std::set<uint32_t> counts;
        for (const bool all_types : {false, true}) for (const bool removes : {false, true}) {
            CompareOptions o;
            o.ignore = unset_fields(run(all_types, removes), {{0x531850, 0x10, 6}});
            EXPECT_LE(o.ignore.size(), 300u);
            counts.insert(same(std::string(all_types ? "all types" : "as they are") + (removes ? ", removed" : ""), run(all_types, removes), o).original_result);
        }
        EXPECT_GT(counts.size(), 2u);
        // The map is closed.
        same("closed", [] { sim::game().small_map_number() = -1; thiscall(0x4d2600, to_guest(city().buildings().at<sim::Building>(0))); thiscall(0x4d28b0, to_guest(city().buildings().at<sim::Building>(0))); return 0u; });
    });
}

TEST_P(CityScreen, Clicks) {
    on_guest([] {
        const NoStep now;
        sim::Map& map = *city().map();
        constexpr addr kZoom = 0x580a50, kResult = 0x57dfb0;
        const sim::Point first{map.view_x(), map.view_y()};
        CompareOptions o;
        o.ignore = {{kResult + 1, 3}};                  // the original copies three bytes that nobody has set
        std::set<uint32_t> kinds;
        size_t targets = 0;
        for (int32_t zoom = 0; zoom < 3; ++zoom) for (int32_t place = 0; place < 4; ++place) {
            static uint32_t found[4];                   // in this process only: counted before the comparison
            const auto clicks = [&, zoom, place] {
                ref<int32_t>(kZoom) = zoom;
                map.view_x() = first.x + (place % 2) * 700;
                map.view_y() = first.y + (place / 2) * 500;
                Hash h;
                for (int32_t y = 3; y < 600; y += 29) for (int32_t x = 5; x < 600; x += 31) {
                    const addr t = thiscall(0x4d6770, to_guest(&city()), {arg(x), arg(y)});
                    h.add(uint32_t(ref<uint8_t>(t)));
                    h.add(ref<uint32_t>(t + 4));
                    ++found[ref<uint8_t>(t) & 3];
                }
                return h.value();
            };
            same("zoom " + std::to_string(zoom) + ", place " + std::to_string(place), clicks, o);
            std::fill(found, found + 4, 0);
            const int32_t zoom_before = ref<int32_t>(kZoom);
            clicks();                                   // also in the running game, to see that there was something to click
            ref<int32_t>(kZoom) = zoom_before;
            map.view_x() = first.x;
            map.view_y() = first.y;
            for (uint32_t k = 1; k < 3; ++k) if (found[k]) { kinds.insert(k); targets += found[k]; }
        }
        std::cout << targets << " targets, " << kinds.size() << " kinds\n";
        EXPECT_GT(targets, 300u);
        // The two searches alone, with everything they find
        for (const addr search : {0x4d6570u, 0x4d64b0u}) same("search", [&] {
            const addr list = thiscall(0x4013a0, call(0x54e221, {0x1c}), {0});
            for (int32_t y = 3; y < 600; y += 41) for (int32_t x = 5; x < 800; x += 43) thiscall(search, to_guest(&city()), {list, arg(x), arg(y)});
            Hash h;
            for (sim::ClickTarget* t : items<sim::ClickTarget>(ref<sim::List>(list))) { h.add(uint32_t(t->kind)); h.add(t->object.value); }
            return h.value() + uint32_t(ref<sim::List>(list).live);
        });
    });
}

TEST_P(CityScreen, Steps) {
    on_guest([] {
        const NoStep now;
        for (uint32_t run = 0; run < 12; ++run) {
            const auto steps = [run] {
                seed(run * 7919 + 1);
                sim::game().restarts_figures() = run % 3 == 0;
                sim::game().dialog() = nullptr;
                if (run % 4 == 0) sim::game().page() = nullptr;
                auto& tasks = *sim::game().player(0)->tasks();
                if (run % 2) tasks.tutorial_is_over() = 0;
                for (int32_t i = 0; i < 25; ++i) {
                    thiscall(0x40b900, game_at(), {arg(i % 5)});
                    if (i % 5 == 0) thiscall(0x40bab0, game_at());
                }
                Hash h;
                for (sim::Person* p : items<sim::Person>(sim::game().people())) if (p) h.add_bytes(p, sim::Person::kBytes);
                return h.value();
            };
            same("run " + std::to_string(run), steps);
        }
    });
}

// The rows of tabs. What the pages do is recorded.
namespace {
uint32_t* g_calls;                                      // count, then the calls
void record(uint32_t v) { if (*g_calls < 60) g_calls[++*g_calls] = v; }
template <addr Function> void recorder(guest::Call& c) {
    record(Function);
    record(Function == 0x4cfc80 || Function == 0x4d0040 || Function == 0x4d01c0 ? c.args[0] : c.r.ecx);
    if (Function == 0x482f40) record(uint8_t(c.args[0]));
    c.r.eax = Function == 0x484c50 || Function == 0x484de0 || Function == 0x484f60 ? 0x7000'0000 + Function : 0;    // no window has this number
}
} // namespace
TEST_P(CityScreen, Tabs) {
    g_calls = ptr<uint32_t>(guest::alloc(256));
    replace(0x482880, recorder<0x482880>, 0);
    replace(0x4cfc80, recorder<0x4cfc80>, 0);
    replace(0x4d0040, recorder<0x4d0040>, 0);
    replace(0x4d01c0, recorder<0x4d01c0>, 0);
    replace(0x484c50, recorder<0x484c50>, 0);
    replace(0x484de0, recorder<0x484de0>, 0);
    replace(0x484f60, recorder<0x484f60>, 0);
    replace(0x482f10, recorder<0x482f10>, 0);
    replace(0x482f40, recorder<0x482f40>, 4);
    on_guest([] {
        const NoStep now;
        std::set<uint32_t> results;
        for (const addr handler : {0x4d14d0u, 0x4d1830u, 0x4d19d0u}) for (int32_t variant = 0; variant < 4; ++variant) {
            const Comparison c = same("handler " + std::to_string(handler) + ", variant " + std::to_string(variant), [=] {
                auto& g = sim::game();
                auto& tasks = *g.player(0)->tasks();
                tasks.tutorial_is_over() = variant == 1;
                tasks.tutorial_step() = 5 - (variant == 2);
                ref<uint8_t>(0x57c5e4) = uint8_t(variant % 2);
                g.tabs() = g.main_window();
                Hash h;
                for (int32_t view = 1; view < 7; ++view) for (uint32_t note = 0; note < 36; ++note) for (int32_t id = 998; id < 1032; ++id) {
                    if (note != 1 && id > 1000) break;
                    g.view() = view;
                    g.page_number(view) = view * 10;
                    *g_calls = 0;
                    call(handler, {to_guest(g.tabs().get()), arg(id), note, 0});
                    h.add_bytes(g_calls, (1 + *g_calls) * 4);
                    h.add_bytes(&g.page_number(0), 0x40);
                    h.add(uint32_t(ref<uint8_t>(0x57c5e5)));
                    if (id == 1022 && handler == 0x4d14d0 && variant == 0) tasks.tutorial_step() = 5;
                }
                return h.value();
            });
            results.insert(c.original_result);
        }
        EXPECT_GE(results.size(), 5u);
    });
}

TEST_P(CityScreen, WorthOfFurniture) {
    on_guest([] {
        const NoStep now;
        const addr value = guest::alloc(4);
        std::vector<sim::Furniture*> all;
        for (int i = 0; i < 6; ++i) if (auto* c = sim::game().company_or_none(i)) for (auto* r : items<sim::Restaurant>(c->restaurants())) for (auto* f : items<sim::Furniture>(r->furniture())) all.push_back(f);
        ASSERT_FALSE(all.empty());
        std::cout << all.size() << " pieces\n";
        const Comparison c = same("worth", [&] {
            Hash h;
            for (sim::Furniture* f : all) for (int i = 0; i < 6; ++i) if (sim::Player* const p = sim::game().player(i).get()) {
                for (const int32_t condition : {f->condition(), 0, 1, 37, 63, 99, 100, 101, -5}) {
                    f->condition() = condition;
                    h.add(thiscall(0x4e5f40, to_guest(f), {to_guest(p), value}));
                    h.add(ref<uint32_t>(value));
                    h.add(thiscall(0x4e5f40, to_guest(f), {to_guest(p), 0}));
                }
                h.add(float_call(0x4e63f0, to_guest(f), {to_guest(p)}));
                const int32_t type = f->type();
                f->type() = 100'000'000;                // no such type
                h.add(float_call(0x4e63f0, to_guest(f), {to_guest(p)}));
                f->type() = type;
            }
            return h.value();
        });
        EXPECT_NE(c.original_result, Hash().value());
    });
}

TEST_P(CityScreen, CornersAndPicture) {
    on_guest([] {
        const NoStep now;
        const addr area = guest::alloc(16), column = guest::alloc(8), number = guest::alloc(8);
        const sim::List& maps = sim::map_ports().library().maps();
        // The original reads what is on the cell that it finds, so only areas count whose corners have one.
        const auto has_state = [](sim::Map& m, sim::Point p, int32_t dx, int32_t dy, int32_t step) {
            using From = sim::Map::From;
            const sim::Cell* c = m.cell_at(p.x, p.y, From::Map);
            if (!c) c = m.cell_at(p.x + dx, p.y + dy, From::Map);
            for (int32_t i = 0; !c && step && i < 5000; ++i) c = m.cell_at(++p.x, ++p.y, From::Map);
            return c && c->state;
        };
        size_t checked = 0;
        for (int32_t i = 0; i < maps.live; ++i) {
            sim::Map& m = *maps.at<sim::Map>(i);
            std::vector<sim::Rect> areas;
            for (int32_t y = -900; y < 9000; y += 270) for (int32_t x = -900; x < 9000; x += 310) {
                const sim::Rect r{x, y, x + 640, y + 480};
                if (has_state(m, {r.left, r.top}, m.two_cells_wide(), m.two_cells_high(), 1) && has_state(m, {r.right, r.top}, -m.two_cells_wide_again(), m.two_cells_high(), 0)) areas.push_back(r);
            }
            checked += areas.size();
            if (areas.empty()) continue;
            same("corners of map " + std::to_string(i), [&] {
                Hash h;
                for (const sim::Rect& r : areas) for (const addr corner : kCorners) {
                    ref<sim::Rect>(area) = r;
                    thiscall(corner, to_guest(&m), {area, column, column + 4});
                    h.add_bytes(ptr(area), 16);
                    h.add_bytes(ptr(column), 8);
                }
                return h.value();
            });
        }
        std::cout << checked << " areas\n";
        EXPECT_GT(checked, 100u);
        same("corner of the view", [&] {
            Hash h;
            for (const int32_t width : {800, 801, 1066, 3200}) for (const int32_t x : {-7, 0, 1234, 99'999}) {
                ref<int32_t>(0x571950) = width;
                ref<int32_t>(0x571954) = width / 2 + 1;
                ref<int32_t>(number) = x;
                ref<int32_t>(number + 4) = -x;
                thiscall(0x4f3490, to_guest(city().map().get()), {number, number + 4});
                h.add_bytes(ptr(number), 8);
            }
            return h.value();
        });
        for (const char* town : {"", "ber", "lon", "xyz"}) {
            CompareOptions o;                           // files are read in other portions, see drawing_objects.h
            o.ignore.emplace_back(0x576788, 0x280);
            for (addr f = 0x576788; f < 0x576a08; f += 0x20) if (ref<addr>(f + 8)) o.ignore.emplace_back(ref<addr>(f + 8), 0x1000);
            for (uint32_t i = 0; i < 48; ++i) if (ref<addr>(0x576e70 + 4 * i)) o.ignore.emplace_back(ref<addr>(0x576e70 + 4 * i), 24);
            o.ignore.emplace_back(ref<addr>(0x586c20), 0x480);
            const Comparison c = same(std::string("picture of ") + town, [&] {
                if (*town) std::strcpy(city().file().short_name, town);
                thiscall(0x4d4880, to_guest(&city()));
                return uint32_t(bool(city().small_picture()));
            }, o);
            EXPECT_EQ(c.original_result, std::strcmp(town, "xyz") ? 1u : 0u) << town;
        }
    });
}
