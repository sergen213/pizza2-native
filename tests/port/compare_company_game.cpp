#include "company_objects.h"
#include <cctype>
#include <filesystem>
#include <fstream>
#include <span>
#include "sim/animation.h"
#include "sim/game_ports.h"
#include "sim/gui_menu.h"
#include "sim/gui_picture.h"
#include "sim/gui_window.h"
#include "sim/map_ports.h"
#include "sim/rivals.h"
#include "sim/sprite_library.h"

using namespace pc2;
using namespace pc2::live;
namespace {
const char* const kSaves[] = {"third-quarter.piz", "campaign-london.piz"};
struct GameTest : CompanyCompare, testing::WithParamInterface<const char*> {};
INSTANTIATE_TEST_SUITE_P(Saves, GameTest, testing::ValuesIn(kSaves), [](const auto& i) { std::string s = i.param; s.resize(s.size() - 4); for (char& c : s) if (c == '-') c = '_'; return s; });

// Some of the people are guests from far away, some have finished whatever they did. Nobody disappears while a company employs him:
// its list would keep him, and the original does not survive that.
void change_people(std::mt19937& engine) {
    using sim::Role;
    sim::List& people = sim::game().people();
    for (int32_t i = 0; i < people.count; ++i) {
        auto* const p = people.at<sim::Person>(i);
        constexpr Role kRoles[] = {Role::CelebrityGuest, Role::Celebrity, Role::FatMan};
        if (is_needed(p->role())) continue;
        if (engine() % 8 == 0 && p->map() && p->figure()) p->role() = kRoles[engine() % 3];
        if (engine() % 3 == 0 && p->hired_by() == -1) p->state() = engine() % 2 ? sim::State::DeadVermin : sim::State::Gone;
    }
    // Percent here: the original collects the companies in an array on its stack, more often the lower this is, and does not check its end.
    for (Company* c : companies()) sim::game().played_city().official_favour()[c->number()] = int32_t(engine() % 101);
    sim::game().missions().expected_visitors() = int32_t(engine() % 4);
    if (engine() % 2) sim::game().shown_person() = people.at<sim::Person>(int32_t(engine() % uint32_t(people.count)));
}
} // namespace

TEST_P(GameTest, Questions) {
    on(GetParam(), [](FunctionTest& test) {
        sim::Game& game = sim::game();
        std::vector<Step> steps;
        for (const guest::addr f : {0x482720u, 0x482820u, 0x488d90u}) steps.push_back(does(f, &game, {}, Result::Whole));
        for (uint32_t role = kAny; role != 0x30; ++role) {
            steps.push_back(does(0x486910, &game, {role}, Result::Whole));
            for (const uint32_t unemployed : {0u, 1u}) steps.push_back(does(0x486b80, &game, {role, unemployed}, Result::Whole));
        }
        for (uint32_t i = kAny; i != 8; ++i) {
            steps.push_back(does(0x488be0, &game, {i}, Result::Whole));
            for (const uint32_t also_users : {0u, 1u}) for (const guest::addr f : {0x486e60u, 0x486ec0u}) if (f == 0x486e60 || i != kAny) steps.push_back(does(f, &game, {i, also_users}, Result::Whole));
            if (i == kAny || (i < 6 && game.company(int32_t(i)))) for (uint32_t city = 0; city < 3; ++city) steps.push_back(does(0x486e20, &game, {city, i}, Result::Whole));
            steps.push_back(does(0x488b30, &game, {i}, Result::Whole));
        }
        for (Company* c : companies()) steps.push_back(does(0x488bc0, &game, {at(c)}, Result::Whole));
        steps.push_back(does(0x488bc0, &game, {0x1000}, Result::Whole));
        for (uint32_t seed = 1; seed <= 6; ++seed) test.compare(steps, [seed] {
            employ_people();
            sim::game().clock().hour = uint8_t(seed * 3);
            sim::game().user() = int32_t(seed % 3);
            std::mt19937 engine(seed);
            for (sim::Person* p : sim::items<sim::Person>(sim::game().people())) if (engine() % 3 == 0) p->hired_by() = -1;
            if (seed == 5) for (int32_t i = 0; i < 6; ++i) if (!sim::game().company(i)) sim::game().company(i) = sim::game().company(0);
        });
        // With a gap between the companies. Nobody can ask about the one that is missing.
        std::erase_if(steps, [](const Step& s) { return s.function == 0x486e20; });
        test.compare(steps, [] { sim::game().company(0) = nullptr; sim::game().company(4) = sim::game().company(1); });
        test.expect_different_answers();
    });
}

TEST_P(GameTest, EndOfAnHour) {
    on(GetParam(), [](FunctionTest& test) {
        sim::Game& game = sim::game();
        for (uint32_t seed = 0; seed <= 6; ++seed) for (const uint8_t hour : {uint8_t(0), uint8_t(3), uint8_t(10)}) {
            SCOPED_TRACE(std::format("seed {}, hour {}", seed, hour));
            test.compare({does(0x486590, &game)}, [=] {
                sim::Game& g = sim::game();
                g.clock().hour = hour;
                g.clock().shown_quarter = uint8_t(seed % 4);
                if (!seed) return;
                busy_companies(seed)();
                std::mt19937 engine(seed);
                change_people(engine);
                sim::host().random_state() = seed * 7919;
            }, kCityWorks);
        }
        test.expect_effect({does(0x486590, &game)});
    });
}
TEST_P(GameTest, EndOfADay) {
    on(GetParam(), [](FunctionTest& test) {
        sim::Game& game = sim::game();
        for (uint32_t seed = 1; seed <= 6; ++seed) for (const uint32_t year_ends : {0u, 1u}) {
            SCOPED_TRACE(std::format("seed {}, year ends {}", seed, year_ends));
            const auto prepare = [=] {
                busy_companies(seed)();
                std::mt19937 engine(seed);
                change_people(engine);
                sim::host().random_state() = seed * 104729;
                ++sim::game().clock().days;
            };
            test.compare({does(0x4867e0, &game, {year_ends})}, prepare, kCityWorks);
            test.compare({does(0x486960, &game), does(0x486960, &game)}, prepare, kCityWorks);
        }
        test.expect_effect({does(0x4867e0, &game, {0})});
        test.expect_effect({does(0x486960, &game)}, [] { std::mt19937 engine(1); change_people(engine); });
    });
}
TEST_P(GameTest, StepsAndPauses) {
    on(GetParam(), [](FunctionTest& test) {
        sim::Game& game = sim::game();
        const Step step = does(0x488c00, &game), pause = does(0x488cc0, &game), resume = does(0x488d20, &game);
        for (const int32_t paused : {0, 1}) for (const int32_t phase : {0, 2, 4}) for (const uint32_t seed : {1u, 2u})
            test.compare({step, step, pause, step, resume, step, resume, step, step, step, pause, pause}, [=] {
                sim::game().paused() = paused;
                guest::ref<int32_t>(0x57c68c) = phase;
                sim::host().random_state() = seed;
            }, kRatesMenus);
        test.expect_effect({step}, [] { sim::game().paused() = 0; });
        test.expect_effect({pause}, [] { sim::game().paused() = 0; });
        test.expect_effect({resume}, [] { sim::game().paused() = 1; });
        // The computer players' own thread pauses without waiting for itself.
        test.compare({pause, resume}, [] { sim::game().paused() = 0; sim::game().rivals()->thread() = sim::host().thread_id(); });
    });
}

// Three threads and all combinations of who works and who waits. Sleep() is where the others change that: at the third call all are done.
TEST_F(CompanyCompare, Lock) {
    on("third-quarter.piz", [](FunctionTest& test) {
        static guest::addr naps;
        naps = guest::alloc(4);
        static const guest::addr nap = guest::make_thunk("nap", [](guest::Call&) {
            sim::Game& g = sim::game();
            if (++guest::ref<int32_t>(naps) % 3 == 0) {
                g.windows_act() = g.rivals_act() = g.figures_act() = 0;
                g.rivals()->is_thinking() = 0;
            } else if (guest::ref<int32_t>(naps) % 3 == 2) g.windows_wait() = !g.windows_wait();
        }, 4);
        sim::Game& game = sim::game();
        for (const uint32_t also_planning : {0u, 1u}) for (int thread = 0; thread < 3; ++thread) for (uint32_t works = 0; works < 16; ++works) for (uint32_t waits = 0; waits < 8; ++waits) {
            // Without anybody who waits this thread waits without a nap, for ever in a copy.
            const bool players = works & 2 || (also_planning && works & 8);
            if (thread == 1 && players && !(waits & 1)) continue;
            if (thread == 2 && (players || works & 1) && !(waits & 1)) continue;
            SCOPED_TRACE(std::format("thread {}, also planning {}, works {}, waits {}", thread, also_planning, works, waits));
            test.compare({does(0x486be0, &game, {also_planning}), does(0x486be0, &game, {0}), does(0x486e00, &game)}, [=] {
                sim::Game& g = sim::game();
                guest::ref<guest::addr>(0x55c08c) = nap;
                const uint32_t me = sim::host().thread_id();
                g.rivals()->thread() = thread == 0 ? me : 0;
                guest::ref<uint32_t>(guest::ref<guest::addr>(0x57c5e0) + 0x830c) = thread == 1 ? me : 0;
                g.windows_act() = works & 1; g.rivals_act() = works >> 1 & 1; g.figures_act() = works >> 2 & 1;
                g.rivals()->is_thinking() = works >> 3 & 1;
                g.rivals_wait() = waits & 1; g.windows_wait() = waits >> 1 & 1; g.figures_wait() = waits >> 2 & 1;
                g.loading() = 1;
            });
        }
        test.expect_effect({does(0x486be0, &game, {0})});
        test.expect_effect({does(0x486e00, &game)}, [] { sim::game().loading() = 1; });
    });
}

TEST_P(GameTest, HousesThatAreGivenUp) {
    on(GetParam(), [](FunctionTest& test) {
        sim::Game& game = sim::game();
        for (Company* c : companies()) {
            for (Restaurant* r : all<Restaurant>(c->restaurants())) for (const int32_t change : {0, 7}) for (const int32_t view : {1, 4}) for (const int32_t shown : {0, 1}) {
                SCOPED_TRACE(std::format("company {}, restaurant {}, change {}, view {}, shown {}", c->number(), r->number(), change, view, shown));
                const std::vector<Step> steps{does(0x486f30, &game, {at(r)})};
                // Over a town no page about restaurants is open: the next one would open, which compare_views.cpp, RestaurantGivenUp, compares.
                const int32_t page = view == 1 ? 0 : shown ? 0x15 : change ? 0x1a : 3;
                const auto prepare = [=] {
                    sim::Game& g = sim::game();
                    r->pending_change() = change;
                    g.view() = view;
                    g.shown_restaurant() = shown ? r : nullptr;
                    g.page_state() = page;
                };
                test.compare(steps, prepare);
            }
            for (Restaurant* r : all<Restaurant>(c->restaurants())) test.compare({does(0x486f20, nullptr, {at(r)})});
            for (sim::Warehouse* w : all<sim::Warehouse>(c->warehouses())) for (const int32_t shown : {0, 1})
                test.compare({does(0x4871a0, &game, {at(w)})}, [=] { sim::game().view() = 1; if (shown) sim::game().shown_building() = w->building(); });
        }
        Restaurant* r = nullptr;
        for (Company* c : companies()) if (!r && c->restaurants().count) r = c->restaurants().at<Restaurant>(0);
        ASSERT_TRUE(r);
        test.expect_effect({does(0x486f30, &game, {at(r)})});
        test.expect_effect({does(0x486f20, nullptr, {at(r)})});
    });
}

TEST_F(CompanyCompare, Planes) {
    on("third-quarter.piz", [](FunctionTest& test) {
        const MemoryFile file;
        sim::Game& game = sim::game();
        for (uint32_t flying = 0; flying < 16; ++flying) {
            const auto prepare = [=] {
                sim::SpriteLibrary& library = sim::map_ports().library();
                sim::AnimationSet& planes = *library.planes();
                for (int32_t i = 0; i < 4; ++i) {
                    if (!(flying >> i & 1)) continue;
                    const int32_t plane = library.company_planes()[i];
                    if (!planes.valid(plane)) planes.add(plane);
                    planes.set_position(plane, 100.75 * i + 7, -50.5 * i);
                    planes.start(plane, i % 3);
                    planes.animations()[plane].running = 1;
                    sim::game().plane_origins()[i] = i + 1;
                }
            };
            test.compare({does(0x487940, &game, {file.stream}), does(0x487a30, &game, {file.stream}), does(0x487940, &game, {file.stream}), does(0x4872b0, &game)}, prepare);
            if (flying == 5) for (const guest::addr f : {0x487940u, 0x487a30u}) test.expect_effect({does(f, &game, {file.stream})}, prepare);
            if (flying == 5) test.expect_effect({does(0x4872b0, &game)}, prepare);
        }
    });
}

namespace {
// Behind the name of a sprite the original writes what happens to be in memory there. This puts zeros in that place. All names have to be found.
void clear_behind_names(std::span<uint8_t> file) {
    constexpr size_t kName = sizeof(sim::LibrarySprite::name), kAll = kName * sim::SpriteLibrary::kRoom;
    const sim::LibrarySprite* const sprites = sim::map_ports().library().sprites();
    const auto are_here = [&](const uint8_t* at) {
        for (int32_t i = 0; i < sim::SpriteLibrary::kRoom; ++i) if (std::strncmp(reinterpret_cast<const char*>(at + size_t(i) * kName), sprites[i].name, kName) != 0) return false;
        return true;
    };
    bool found = false;
    for (size_t at = 0; at + kAll <= file.size(); ++at) {
        if (!are_here(&file[at])) continue;
        for (size_t i = at; i < at + kAll; i += kName) { const auto name = file.subspan(i, kName); std::ranges::fill(std::ranges::find(name, 0), name.end(), uint8_t(0)); }
        found = true;
        at += kAll - 1;
    }
    if (!found) std::abort();
}
// The window with the progress is opened by the dialog that loads. Here somebody only writes down what it would show.
struct Progress {
    static inline guest::addr calls, sum;
    guest::addr show, pump;
    Progress() {
        calls = guest::alloc(4); sum = guest::alloc(4);
        show = guest::make_thunk("progress", [](guest::Call& c) { ++guest::ref<int32_t>(calls); guest::ref<uint32_t>(sum) = (guest::ref<uint32_t>(sum) ^ c.args[0] ^ c.args[1] << 16) * 16777619; }, 12);
        pump = guest::make_thunk("handle messages", [](guest::Call&) { ++guest::ref<int32_t>(calls); }, 4);
    }
    void use() const {                                          // only in a copy: the game needs them
        put_in_place(0x52fd70, show);
        put_in_place(0x525a10, pump);
        static Ports ports;
        sim::set_game_ports(ports);
    }
private:
    // The rest is that of the game.
    struct Ports final : sim::GamePorts {
        sim::GamePorts& real = sim::game_ports();
        void show_progress(int32_t percent) override {
            guest::thiscall(0x52fd70, guest::ref<guest::addr>(0x57c5f4), {0x3f7, uint32_t(percent), 0});
            guest::thiscall(0x525a10, guest::ref<guest::addr>(0x57c5e0), {0});
        }
        void sleep(uint32_t ms) override { real.sleep(ms); }
        int32_t& save_version() override { return real.save_version(); }
        uint32_t& start_year() override { return real.start_year(); }
        int32_t position(sim::Reader& r) override { return real.position(r); }
        int32_t position(sim::Writer& w) override { return real.position(w); }
        void go_to(sim::Writer& w, int32_t position) override { real.go_to(w, position); }
        bool has_failed(sim::Reader& r) override { return real.has_failed(r); }
        sim::Ptr<sim::Recipe>& shown_recipe() override { return real.shown_recipe(); }
        void show_waiting(bool on) override { real.show_waiting(on); }
        void write_now(char* text, void* time) override { real.write_now(text, time); }
        sim::Writer* create_save(bool automatic, int32_t number) override { return real.create_save(automatic, number); }
        bool close(sim::Writer* w) override { return real.close(w); }
    };
};
} // namespace

// The same for the names of the pictures in windows, those of the small map's labels: what the original leaves behind them comes from its stack.
static void clear_behind_picture_names() {
    const auto& menu = guest::ref<sim::gui::MenuSystem>(guest::ref<guest::addr>(0x57c5e0));
    for (int32_t i = 0; i < menu.count; ++i) for (int32_t k = 0; k < menu.windows[i]->count; ++k) {
        sim::gui::Element& e = *menu.windows[i]->in_order[k].element;
        if (e.kind != sim::gui::Kind::Picture) continue;
        auto& p = static_cast<sim::gui::PictureElement&>(e);
        if (p.shows == sim::gui::PictureElement::Shows::Sprite) std::ranges::fill(std::ranges::find(p.picture.name, 0), std::end(p.picture.name), char(0));
    }
}
// The whole game, written, deleted, read and written again. The files are compared byte by byte, and all memory.
TEST_P(GameTest, SavedGame) {
    on(GetParam(), [](FunctionTest& test) {
        const MemoryFile file;
        const Progress progress;
        const auto stage = guest::alloc(4);
        sim::Game& game = sim::game();
        static const guest::addr clear_names = guest::make_thunk("clear behind names", [](guest::Call&) { clear_behind_names({guest::ptr<uint8_t>(MemoryFile::data), guest::ref<uint32_t>(MemoryFile::used)}); }, 0);
        const Step save = does(0x487b50, &game, {file.stream}), load = does(0x488110, &game, {file.stream, stage}, Result::Whole), names{clear_names, 0, {}, Result::Nothing, "names"};
        const auto replace_progress = [&] { progress.use(); };
        test.compare({save, names}, {}, kRatesMenus);
        test.compare({save, names, does(0x487310, &game)}, {}, kRatesMenus);
        // Some objects keep a field that nobody sets when they are loaded. There are few of them.
        static const guest::addr clear_pictures = guest::make_thunk("clear behind names of pictures", [](guest::Call&) { clear_behind_picture_names(); }, 0);
        const auto compare_loading = [&](std::vector<Step> steps, const std::function<void()>& prepare) {
            steps.push_back({clear_pictures, 0, {}, Result::Nothing, "names of pictures"});
            CompareOptions options = kRatesMenus;
            options.unset.emplace();
            options.ignore.emplace_back(stage, 4);      // the name of the damaged part: ours are other words at another place
            test.compare(steps, prepare, options);
        };
        compare_loading({save, names, load}, replace_progress);
        // Not with people in other roles: the original cannot load somebody whose figure does not fit.
        for (const uint32_t seed : {1u, 2u}) compare_loading({save, names, load, save, names}, [&] { replace_progress(); vary_companies(seed); });
        test.expect_effect({save});
        test.expect_effect({does(0x487310, &game)});
        // Damage at the places that the original looks at.
        const guest::addr damage = guest::alloc(8);
        static guest::addr where;
        where = damage;
        static const guest::addr spoil = guest::make_thunk("spoil the file", [](guest::Call&) {
            const uint32_t at = guest::ref<uint32_t>(where);
            const uint32_t place = at < 0x100 ? at : guest::ref<uint32_t>(MemoryFile::data + at - 0x100);
            guest::ref<uint32_t>(MemoryFile::data + place) = guest::ref<uint32_t>(where + 4);
        }, 0);
        struct Spoilt { uint32_t at, value; };          // 0x100 + n: at the place that entry n of the directory names
        for (const Spoilt s : {Spoilt{0x1c, 0}, {0x20, 40}, {4, 1}, {8, 1}, {0, 1}, {0x18, 1}, {0x10, 1}, {0xc, 1}, {0x104, uint32_t(-1)}, {0x104, 1'000'000}, {0x100, uint32_t(-5)}, {0x100, 100'001}, {0x118, uint32_t(-1)}, {0x118, 100'001}}) {
            SCOPED_TRACE(std::format("damage {:#x}, {}", s.at, int32_t(s.value)));
            compare_loading({save, names, {spoil, 0, {}, Result::Nothing, "damage"}, load}, [&] { replace_progress(); guest::ref<uint32_t>(where) = s.at; guest::ref<uint32_t>(where + 4) = s.value; });
        }
    });
}

// Real files. Both copies run at the same time, so each has file numbers of its own. The time of saving is the only difference.
TEST_P(GameTest, SavedFile) {
    on(GetParam(), [saves = dir / "Save/Games"](FunctionTest& test) {
        constexpr guest::addr kSaveTo = 0x487520;
        static std::filesystem::path directory;
        static uint8_t original;
        directory = saves;
        original = guest::ref<uint8_t>(kSaveTo);
        static const auto number = [](bool automatic) { return (automatic ? 3u : 7u) + (guest::ref<uint8_t>(kSaveTo) != original ? 100u : 0u); };
        static const auto file = [](bool automatic) { return directory / std::format("{}_{:03}.piz", automatic ? "auto" : "save", number(automatic)); };
        static const guest::addr save = guest::make_thunk("save", [](guest::Call& c) { c.r.eax = guest::thiscall(kSaveTo, c.r.ecx, {c.args[0], number(!c.args[0])}); }, 4);
        static const guest::addr sum = guest::make_thunk("sum of the file", [](guest::Call& c) {
            const bool automatic = c.args[0];
            std::ifstream f(file(automatic), std::ios::binary);
            std::vector<uint8_t> bytes{std::istreambuf_iterator<char>(f), {}};
            if (bytes.size() < 0x6cc) std::abort();     // nothing was saved
            std::fill_n(&bytes[0xd8], 16, uint8_t(0));  // the time, and in the title of an automatic save its digits
            if (automatic) for (size_t i = 0; i < 64; ++i) if (std::isdigit(bytes[i])) bytes[i] = '0';
            clear_behind_names(bytes);
            uint32_t hash = 2166136261;
            for (const uint8_t b : bytes) hash = (hash ^ b) * 16777619;
            c.r.eax = hash;
            std::filesystem::permissions(file(automatic), c.args[1] ? std::filesystem::perms::owner_read : std::filesystem::perms::owner_all);
        }, 8);
        sim::Game& game = sim::game();
        const auto title = guest::alloc(64);
        std::strcpy(guest::ptr<char>(title), "A title");
        const Step named{save, at(&game), {title}, Result::Whole, "save"}, automatic{save, at(&game), {0}, Result::Whole, "automatic save"};
        const auto check = [](uint32_t is_automatic, uint32_t protect) { return Step{sum, 0, {is_automatic, protect}, Result::Whole, "file"}; };
        for (const int32_t paused : {0, 1}) test.compare({named, check(0, 0), automatic, check(1, 0)}, [=] { sim::game().paused() = paused; }, kRatesMenus);
        test.compare({named, check(0, 1), named, check(0, 0)}, {}, kRatesMenus);     // a protected file is written over all the same
        for (const char* const name : {"save_007.piz", "save_107.piz", "auto_003.piz", "auto_103.piz"}) EXPECT_TRUE(std::filesystem::exists(directory / name)) << name;
    });
}
