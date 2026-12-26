// Functions that the high-resolution pictures, the wide screen and the input put a hook on: native code that calls them has to be seen by the
// hook, and has to get the same result as without one.
#include "compare.h"
#include <array>
#include <atomic>
#include <numeric>
#include <utility>
#include "sim/animation.h"
#include "sim/drawing_ports.h"
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/picture.h"
#include "sim/sprite.h"
#include "sim/surface.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ref;
class Watched : public Compare {
protected:
    void SetUp() override {
        if (!std::getenv("PC2_GAME_DIR")) GTEST_SKIP() << "PC2_GAME_DIR is not set";
        dir = std::filesystem::temp_directory_path() / ("pc2-port-" + std::to_string(getpid()));
        std::filesystem::create_directories(dir);
        game = new Game;                            // with native code
        ASSERT_TRUE(game->start(std::getenv("PC2_GAME_DIR"), dir)) << game->error;
        ASSERT_TRUE(game->to_menu());
    }
    struct Function { addr at; const char* name; size_t arguments; std::function<uint32_t()> use; };
    static constexpr size_t kMost = 32, kMostArguments = 8;
    static inline std::array<addr, kMost> originals;
    static inline std::array<std::atomic<uint32_t>, kMost> calls;
    template <size_t I, size_t... A> static void count(guest::Call& c, std::index_sequence<A...>) {
        ++calls[I];
        c.r.eax = guest::thiscall(originals[I], c.r.ecx, {c.args[A]...});
    }
    template <size_t I, size_t N> static void counter(guest::Call& c) { count<I>(c, std::make_index_sequence<N>{}); }
    template <size_t I, size_t... N> static guest::Handler counter_for(size_t arguments, std::index_sequence<N...>) {
        constexpr guest::Handler kAll[] = {counter<I, N>...};
        return kAll[arguments];
    }
    template <size_t... I> static void put_hooks(const std::array<Function, sizeof...(I)>& all, std::index_sequence<I...>) {
        const auto put = [&]<size_t K>() {
            const Function& f = all[K];
            originals[K] = guest::hook(f.at, f.name, counter_for<K>(f.arguments, std::make_index_sequence<kMostArguments>{}), uint32_t(f.arguments * 4), 5);
        };
        (put.template operator()<I>(), ...);
    }
    static uint32_t hash(const void* p, size_t bytes) {
        uint32_t h = 2166136261u;
        for (size_t i = 0; i < bytes; ++i) h = (h ^ static_cast<const uint8_t*>(p)[i]) * 16777619;
        return h;
    }
};
} // namespace

TEST_F(Watched, HooksSeeEveryCall) {
    on_guest([] {
        constexpr int32_t kWidth = 60, kHeight = 40, kTwoBytes = 2;
        sim::Surface& display = sim::drawing_ports().display_surface();
        sim::Surface& surface = *display.new_child();
        sim::Sprite& paper = *sim::new_sprite(kWidth, kHeight);
        paper.aim(surface);
        const auto on_paper = [&](auto draw) {
            return [&, draw] {
                for (int32_t i = 0; i < kWidth * kHeight; ++i) paper.wide_pixels()[i] = uint16_t(i * 31);
                draw();
                return hash(paper.pixels(), size_t(paper.data_bytes()));
            };
        };
        sim::Picture& picture = *sim::new_picture(20, 10, kTwoBytes);
        std::iota(picture.data().get(), picture.data().get() + picture.data_bytes(), uint8_t(1));
        sim::Sprite& sprite = *sim::new_sprite(16, 12);
        // Only sprites of 256 colours can be turned.
        sim::Sprite& arrow = *sim::new_sprite(8, 6);
        arrow.bits_per_pixel() = 8;
        arrow.row_bytes() = 8;
        arrow.data_bytes() = 48;
        std::iota(arrow.data().get(), arrow.data().get() + 48, uint8_t(1));
        const auto turned = [&](auto turn) {
            return [&, turn] {
                arrow.turn() = sim::Sprite::kNotTurned;
                turn();
                return hash(arrow.turned_copy().get(), 48);
            };
        };

        auto& menu = ref<sim::gui::MenuSystem>(ref<addr>(0x57c5e0));
        sim::gui::Window& window = *menu.find(int32_t(menu.open(sim::Rect{10, 10, 300, 200}, 0)));
        sim::gui::Canvas& canvas = *window.add_canvas(1, 5, 6, kWidth, kHeight);
        const auto on_canvas = [&](auto draw) {
            return [&, draw] {
                canvas.clear();
                draw();
                return hash(canvas.sprite->pixels(), size_t(canvas.sprite->data_bytes()));
            };
        };
        int32_t next_id = 10;
        const auto all = std::to_array<Function>({
            {0x539550, "clear", 0, on_paper([&] { surface.clear(); })},
            {0x5395a0, "fill", 3, on_paper([&] { surface.fill({3, 4, 20, 90}, 0x1234); })},
            {0x539860, "show", 0, [&] { surface.show(); return 0u; }},
            {0x53a780, "draw image", 7, on_paper([&] { sprite.fill(0x4321); sprite.draw(surface, 5, 6); })},
            {0x53d6c0, "fill sprite", 1, on_paper([&] { paper.fill(0x4321); })},
            {0x5374e0, "draw picture", 7, on_paper([&] { picture.draw(surface, 7, 8); picture.draw(surface, 30, 20, 9, 5, 2, 3); })},
            {0x537390, "capture", 3, on_paper([&] {
                sim::Picture* const copy = sim::new_picture(20, 10, kTwoBytes);
                EXPECT_TRUE(copy->capture(surface, 9, 9));
                std::memcpy(paper.pixels(), copy->data().get(), size_t(copy->data_bytes()));
                sim::delete_picture(copy);
            })},
            {0x53d840, "turn", 1, turned([&] { arrow.turn_to(2); })},
            {0x53dd90, "hide every second pixel", 0, turned([&] { arrow.turn_to(1); arrow.draw_checkered(); })},
            {0x53cf40, "delete sprite", 0, [] { sim::delete_sprite(sim::new_sprite(3, 3)); return 0u; }},
            {0x537350, "delete picture", 0, [] { sim::delete_picture(sim::new_picture(3, 3, kTwoBytes)); return 0u; }},
            {0x521790, "line", 5, on_canvas([&] {
                sim::gui::Brush* const brush = canvas.round_brush(0x80ff, 3);
                canvas.line(1, 2, 50, 30, brush);
                canvas.line(3, 30, 40, 1, 0xff00ff);
                canvas.frame(8, 8, 20, 20, 0x102030);
                sim::gui::Canvas::delete_brush(brush);
            })},
            {0x5219a0, "fill canvas", 5, on_canvas([&] { canvas.fill(4, 5, 30, 20, 0xff0080); })},
            {0x52d1c0, "bullet", 5, on_paper([&] { sim::gui::ports().draw_bullet(surface, 20, 20, 6, 0x80ff00); })},
            {0x530f80, "add element", 2, [&] { return uint32_t(window.add_canvas(next_id++, 1, 1, 4, 4) != nullptr); }},
            {0x531400, "move element", 3, [&] { EXPECT_FALSE(window.move(999, 1, 1)); return uint32_t(window.move(1, 15, 16)) * 1000 + uint32_t(canvas.x); }},
            {0x5314a0, "position of an element", 3, [&] {
                int32_t x = -1, y = -1;
                EXPECT_FALSE(window.position(999, x, y));
                EXPECT_EQ(x, -1);
                EXPECT_TRUE(window.position(1, x, y));
                return uint32_t(x * 1000 + y);
            }},
            {0x5314f0, "area of an element", 2, [&] {
                sim::Rect r{};
                EXPECT_TRUE(window.area_of(1, r));
                return hash(&r, sizeof r);
            }},
        });
        static_assert(all.size() <= kMost);
        std::vector<uint32_t> direct;
        for (const Function& f : all) direct.push_back(f.use());
        put_hooks(all, std::make_index_sequence<all.size()>{});
        for (size_t i = 0; i < all.size(); ++i) {
            ASSERT_TRUE(originals[i]) << all[i].name;
            const uint32_t before = calls[i];
            EXPECT_EQ(all[i].use(), direct[i]) << all[i].name << ": another result behind a hook";
            EXPECT_GT(calls[i], before) << all[i].name << ": the hook does not see it";
        }
        menu.close(&window);
    });
}
