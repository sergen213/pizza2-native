#include "toolkit.h"
#include <cstdlib>
#include <atomic>
#include <sys/mman.h>
#include "port/windows.h"
#include "sim/gui_canvas.h"
#include "sim/gui_slider.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ref, guest::thiscall;
using gui::Kind, gui::Message, gui::InputMessage;
constexpr InnerFunction kPicture{0x531850, 0x10, 6};            // see compare_windows.cpp

size_t pictures(const sim::windows::Layout& l) {
    size_t n = 0;
    for (const sim::windows::Element& e : l.elements) n += std::holds_alternative<sim::windows::Frames>(e) ? size_t(std::get<sim::windows::Frames>(e).count) : std::holds_alternative<sim::windows::Picture>(e);
    return n;
}

class ToolkitCompare : public Toolkit {
protected:
    static uint32_t tell(addr element, Message m, int32_t value = 0, uint32_t data = 0) {
        return thiscall(ref<addr>(ref<addr>(element) + 0xc), element, {uint32_t(m), uint32_t(value), data});
    }
    struct Test { Message message; std::vector<int32_t> values; uint32_t data = 0; };
    static void fill_buffer() {
        ref<sim::Point>(buffer) = {300, 200};
        ref<std::array<uint32_t, 3>>(buffer + 0x20) = {0x2040ff, 0xff000000, 0x40ff20};
        ref<gui::Format>(buffer + 0x40) = {90, 30, 0, 3, 1, 2};
        ref<gui::Format>(buffer + 0x60) = {60, 20, 0, -100, 2, 1};
        text("Seventeen & one\nsecond line", 0x400);
        text("7", 0x500);
        text("%d of 100", 0x540);
        text("", 0x580);
        text("A rather long text that has to be broken into several lines because it does not fit into the width of its element", 0x600);
    }
    static std::vector<Test> tests(Kind k) {
        using enum Message;
        const uint32_t point = buffer, colours = buffer + 0x20, wide = buffer + 0x40, narrow = buffer + 0x60, words = buffer + 0x400, digit = buffer + 0x500, nothing = buffer + 0x580, sentence = buffer + 0x600, out = buffer + 0x80;
        std::vector<Test> all{{IsPressed, {0}}, {GetColour, {0}}, {SetColour, {0x10ff80}}, {GetColour, {0}}, {SetHoverColour, {0x8010ff}}, {SetActiveColour, {0xffff}}, {GetActiveColour, {0}}, {GetHoverColour, {0}},
                              {MouseMove, {0}, point}, {MouseLeave, {0}, point}, {Cancel, {0}}, {Message(1000), {1}}};
        const auto add = [&](std::initializer_list<Test> more) { all.insert(all.end(), more); };
        if (k == Kind::Button || k == Kind::TextButton) add({{SetState, {1, 0, 2, 1}}, {IsPressed, {0}}, {SetExactState, {0, 1, 2, 3, 0}}, {SetMode, {1, 0, 2, 0}}, {Click, {0}}, {SetMode, {1}}, {Click, {0, 0}}, {SetMode, {0}}, {GetPictures, {0}}});
        if (k == Kind::Button) add({{Locked, {0}}, {Unlocked, {0}}, {SetMode, {3}}, {LeftPress, {0}, point}, {Repeat, {0, 0}}, {LeftRelease, {0}, point}, {SetMode, {0}}});
        if (k == Kind::TextButton || k == Kind::Text) add({{SetText, {0}, words}, {GetText, {0}}, {SetFormat, {0}, wide}, {SetFormat, {0}, narrow}, {SetText, {0}, nothing}, {SetText, {0}, sentence}, {GetFont, {0}}, {HasFont, {0}}, {HasText, {0}}, {TextOf, {0}}, {HasColour, {0}}, {ColourOf, {0}}, {HasWidth, {0}}, {WidthOf, {0}}, {HasAlign, {0}}, {AlignOf, {0}}, {HasHeight, {0}}, {HeightOf, {0}}, {HasVertical, {0}}, {VerticalOf, {0}}, {HasTextOffset, {0}}, {TextOffsetOf, {0}}, {SetTextOffset, {2}}});
        if (k == Kind::Text) add({{GetLines, {0}}, {GetHeight, {0}}, {SetFirstLine, {1, 5, -1, 0}}, {GetFirstLine, {0}}, {SetVertical, {0, 1, 2}}, {GetStyle, {0}}});
        if (k == Kind::Input) add({{GetAllowed, {0}}, {SetAllowed, {0, 1, 2, 3}}, {SetText, {0}, digit}, {GetText, {0}}, {SetCursorColour, {0xff}}, {GetCursorColour, {0}}, {Activate, {0}}, {Key, {'4', 'x', 'Y', ' ', 8, 0x25, 0x27, 0x24, 0x23, 0x2e, '9', 9}}, {Activate, {0}}, {Key, {'1', 27}}, {Activate, {0}}, {Key, {'2', 13}}, {SetText, {0}, words}});
        if (k == Kind::Slider) add({{SetColours, {0}, colours}, {SetFirst, {0}}, {SetLast, {100}}, {SetValue, {50, 200, -5, 33}}, {GetValue, {0}}, {GetValue, {0}, 1}, {SetReversed, {1}}, {IsReversed, {0}}, {SetValue, {20}}, {SetReversed, {0}}, {SetLowest, {10}}, {SetHighest, {90}}, {SetValue, {5, 95, 60}}, {SetStep, {-1, 7}}, {GetStep, {0}}, {Step, {1, 1, 0}},
                                     {SetFollowing, {1, 0}}, {SetWhole, {1, 0}}, {GetThumbPosition, {0}, out}, {GetFirst, {0}}, {GetLast, {0}}, {GetSliderStyle, {0}}, {SetThumbs, {2}}, {SetValue, {70}, 1}, {SetValue, {30}}, {GetValue, {0}, 1}, {SetThumbs, {1}}, {SetFirst, {200}}, {SetValue, {150}}, {SetFirst, {0}}});
        if (k == Kind::Picture) add({{GetContent, {0}, out}, {GetPicture, {0}}, {SetTurn, {3}}, {GetTurn, {0}}, {SetTurn, {0}}, {StartAnimation, {0}}, {IsPressed, {0}}, {StopAnimation, {0}}, {StartAnimation, {0}}, {LeftPress, {0}, point}, {LeftRelease, {0}, point}, {RightRelease, {0}, point}});
        if (k == Kind::Canvas) add({{GetContent, {0}, out}, {LeftPress, {0}, point}, {MouseMove, {0}, point}, {LeftRelease, {0}, point}, {RightPress, {0}, point}, {RightRelease, {0}, point}});
        return all;
    }
    struct Built { addr window; std::vector<std::pair<addr, int32_t>> elements; int32_t number; };
    static Built build(const port::WindowFunction& f) {
        Built b{guest::call(f.builder, {buffer + 0x100}), {}, ref<int32_t>(buffer + 0x100)};
        ref<gui::Window>(b.window).handler = recorder;
        const auto count = int32_t(thiscall(0x5312e0, b.window));
        for (int32_t i = 0; i < count; ++i) {
            const addr e = thiscall(0x5312f0, b.window, {uint32_t(i), buffer + 0x104});
            b.elements.emplace_back(e, ref<int32_t>(buffer + 0x104));
        }
        return b;
    }
    static void show(const Built& b) {
        call(0x523d60, {uint32_t(b.number)});
        step();
    }
    static sim::Point middle(const Built& b, addr element) {
        const auto& e = ref<gui::Element>(element);
        const auto& w = ref<gui::Window>(b.window);
        return {std::clamp(w.inside.left + (e.area.left + e.area.right) / 2, 0, 799), std::clamp(w.inside.top + (e.area.top + e.area.bottom) / 2, 0, 599)};
    }
    // Runs the script with every window of the game.
    void every_window(void (*script)(const Built&)) {
        on_guest([&] {
            prepare();
            const Installed native(install_native);
            const char* const only = std::getenv("PC2_WINDOW");
            auto* const drawn = static_cast<std::atomic<uint32_t>*>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0)); // from the copies
            size_t ignored = 0, windows = 0, empty = 0;
            for (const port::WindowFunction& f : port::window_functions()) {
                if (f.window == sim::Window::HeadquartersScreen) continue;  // needs a running game: compare_windows
                if (only && int(f.window) != std::atoi(only)) continue;
                const auto run = [&] {
                    Hash h;
                    fill_buffer();
                    begin(h);
                    script(build(f));
                    log = nullptr;
                    drawn->store(uint32_t(std::ranges::count_if(pixels(), [](uint16_t p) { return p != 0; })));
                    return h.value();
                };
                CompareOptions o = options();
                o.unset = {kPicture};
                const Comparison c = native.compare(run, o);
                EXPECT_LE(c.unset_fields, 100 + 40 * pictures(sim::layout_of(f.window))) << "too much is unset to prove anything, window " << int(f.window);
                EXPECT_TRUE(c) << "window " << int(f.window) << ", " << c.unset_fields << " ignored: " << c << first_difference();
                ignored += c.unset_fields;
                ++windows;
                empty += *drawn < 100;
            }
            std::cout << windows << " windows, " << empty << " of them without a picture, " << ignored << " fields ignored\n";
        });
    }
};
} // namespace

TEST_F(ToolkitCompare, Elements) {
    every_window([](const Built& b) {
        show(b);
        for (const auto& [e, id] : b.elements) {
            for (const Test& t : tests(ref<gui::Element>(e).kind)) for (const int32_t v : t.values) {
                if (t.message != Message::SetThumbs || v != 2) { record(tell(e, t.message, v, t.data)); continue; }
                // No slider of the game has pictures for a second thumb; the original would then use a deleted sprite. These have the numbers.
                char (&name)[64] = ref<gui::Slider>(e).thumbs[0][0].name;
                const std::array<char, 64> own = std::to_array(name);
                std::strcpy(name, "BEWERTUNG__00.SPR");
                record(tell(e, t.message, v, t.data));
                std::ranges::copy(own, name);
            }
            const auto& a = ref<gui::Element>(e);
            for (int32_t y = 0; y < 30; y += 7) for (int32_t x = -1; x < 60; x += 9) {
                record(thiscall(ref<addr>(a.vtable + 0x10), e, {uint32_t(x), uint32_t(y)}) != 0);
                record(thiscall(ref<addr>(a.vtable + 0x14), e, {uint32_t(x), uint32_t(y)}) != 0);
            }
            step(60);
        }
    });
}
// The class that all elements come from. No window has one of it, but the table of the class has the function.
TEST_F(ToolkitCompare, PlainElement) {
    on_guest([&] {
        prepare();
        const Installed native(install_native);
        const auto run = [] {
            Hash h;
            begin(h);
            const addr number = call(0x523ad0, {10, 10, 300, 300, 0}), window = call(0x528040, {number, 0});
            for (const uint32_t frees : {0u, 1u}) {
                const addr e = guest::call(0x54e221, {sizeof(gui::Element)});
                std::memset(guest::ptr(e), 0, sizeof(gui::Element));
                ref<gui::Element>(e).create(7, 3, 4, ref<gui::Window>(window), Kind::Text);
                for (auto* const words : {&ref<gui::Element>(e).hint, &ref<gui::Element>(e).help}) {
                    const addr copy = guest::call(0x54e221, {20});
                    std::strcpy(guest::ptr<char>(copy), "a hint");
                    words->value = copy;
                }
                h.add(thiscall(0x520af0, e, {frees}));
                if (!frees) h.add_bytes(guest::ptr(e), sizeof(gui::Element));
            }
            log = nullptr;
            return h.value();
        };
        const Comparison c = native.compare(run, options());
        EXPECT_TRUE(c) << c;
        EXPECT_FALSE(native.compare_with_nothing(run, options()));
    });
}
TEST_F(ToolkitCompare, Mouse) {
    every_window([](const Built& b) {
        show(b);
        for (const auto& [e, id] : b.elements) {
            const sim::Point p = middle(b, e), beside{std::max(p.x - 60, 0), std::max(p.y - 40, 0)};
            mouse(InputMessage::kMouseMove, p);
            step(10);
            mouse(InputMessage::kLeftDown, p);
            step(600);
            mouse(InputMessage::kMouseMove, {p.x + 7, p.y + 3});
            step();
            mouse(InputMessage::kMouseMove, beside);
            step();
            mouse(InputMessage::kMouseMove, p);
            mouse(InputMessage::kLeftUp, p);
            step();
            mouse(InputMessage::kRightDown, p);
            mouse(InputMessage::kRightUp, p);
            for (const int key : {int('3'), int('k'), 8, 9}) input(InputMessage::kCharacter, uint32_t(key));
            input(InputMessage::kWheel, uint32_t(120) << 16, uint32_t(p.x) | uint32_t(p.y) << 16);
            input(InputMessage::kWheel, uint32_t(-120) << 16, uint32_t(p.x) | uint32_t(p.y) << 16);
            step(50);
        }
        input(InputMessage::kCharacter, 13);
        input(InputMessage::kCharacter, 27);
        input(InputMessage::kCharacter, 'q');
        step(2000);
        step(2000);                                                 // hints
    });
}
TEST_F(ToolkitCompare, WindowFunctions) {
    every_window([](const Built& b) {
        const auto w = [&](addr f, std::initializer_list<uint32_t> a) { const uint32_t r = thiscall(f, b.window, a); record(r); return r; };
        show(b);
        const addr x = buffer + 0x110, y = buffer + 0x114, r = buffer + 0x120;
        const auto results = [&] { for (uint32_t i = 0; i < 8; ++i) record(ref<uint32_t>(x + i * 4)); };
        std::vector<int32_t> ids;
        for (const auto& [e, id] : b.elements) {
            const auto i = uint32_t(id);
            ids.push_back(id);
            w(0x5314a0, {i, x, y}); results();
            w(0x5314f0, {i, r}); results();
            w(0x531570, {i, x, y}); results();
            w(0x531400, {i, uint32_t(ref<gui::Element>(e).x + 3), uint32_t(ref<gui::Element>(e).y - 2)});
            w(0x531620, {i, 1}); step();
            w(0x531780, {i});
            w(0x531620, {i, 0});
            w(0x5316f0, {i, 0}); step();
            w(0x5316b0, {i});
            w(0x52ff20, {i}); w(0x52ff30, {i}); w(0x52fef0, {i});
            thiscall(0x531f50, b.window, {i, text("A hint\nwith two lines")});
            thiscall(0x531fb0, b.window, {i, 1, text("help")});
            mouse(InputMessage::kMouseMove, middle(b, e));
            step(3000);
            step();
            mouse(InputMessage::kMouseMove, {799, 1});
            step();
            thiscall(0x531f80, b.window, {i});
            thiscall(0x531470, b.window, {i, 1});
            thiscall(0x531d10, b.window, {i, 0});
            if (id % 3 == 0) w(0x531740, {i});
            if (id % 5 == 0) thiscall(0x532a30, b.window, {i, uint32_t('a' + id % 20)});
        }
        w(0x52ff20, {987654}); w(0x52ff30, {987654});
        for (uint32_t key = 'a'; key < 'v'; ++key) input(InputMessage::kCharacter, uint32_t(key));
        step();
        call(0x527ee0, {uint32_t(b.number)}); step();
        call(0x527f80, {uint32_t(b.number)}); step();
        call(0x523f10, {uint32_t(b.number)}); step();
        call(0x523d60, {uint32_t(b.number)});
        record(call(0x528040, {uint32_t(b.number), x})); results();
        ids.resize(std::min<size_t>(ids.size(), 5));
        for (const int32_t id : ids) w(0x5311a0, {uint32_t(id)});
        step();
        record(call(0x526700, {b.window}));
        step();
    });
}
