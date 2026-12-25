// What the windows of the game do not do by themselves, or not in every way.
#include "toolkit.h"
#include <cstdlib>
#include "sim/gui_canvas.h"
#include "sim/gui_cursor.h"
#include "sim/gui_slider.h"

using namespace pc2;
using namespace pc2::live;
namespace {
using guest::addr, guest::ref, guest::thiscall;
using gui::Kind, gui::Message, gui::InputMessage, gui::Note;
constexpr InnerFunction kPicture{0x531850, 0x10, 6}, kSetPicture{0x531910, 8, 7}, kAddSprite{0x5317b0, 0x14, 7};   // see compare_windows.cpp
constexpr const char* kFont = "VERDANA8.fnt";

class ToolkitScripts : public Toolkit {
protected:
    static uint32_t u(int32_t v) { return uint32_t(v); }
    static uint32_t record_call(addr f, uint32_t self, std::initializer_list<uint32_t> a, std::source_location from = std::source_location::current()) { const uint32_t r = thiscall(f, self, a); record(r, from); return r; }
    // A window of its own, 700 x 500 at 50, 40, without a background.
    static addr window(int x = 50, int y = 40, int width = 700, int height = 500) {
        const uint32_t number = call(0x523ad0, {u(x), u(y), u(width), u(height), recorder});
        call(0x523d60, {number});
        return call(0x528040, {number, 0});
    }
    static addr element(addr w, int id) { return thiscall(0x52ff20, w, {u(id)}); }
    static void record_place(addr w, int id, std::source_location from = std::source_location::current()) {
        const auto& e = ref<gui::Element>(element(w, id));
        for (const int32_t v : {e.area.left, e.area.top, e.area.right, e.area.bottom, e.x, e.y}) record(u(v), from);
    }
    static void results(uint32_t at = 0x100, uint32_t count = 8, std::source_location from = std::source_location::current()) { for (uint32_t i = 0; i < count; ++i) record(ref<uint32_t>(buffer + at + i * 4), from); }
    void script(void (*steps)(), size_t most_ignored = 40, std::vector<std::pair<addr, uint32_t>> (*others_memory)() = nullptr) {
        on_guest([&] {
            prepare();
            CompareOptions o = options();
            if (others_memory) std::ranges::copy(others_memory(), std::back_inserter(o.ignore));
            const Installed native(install_native);
            const auto run = [&] {
                Hash h;
                begin(h);
                steps();
                log = nullptr;
                return h.value();
            };
            auto unset = unset_fields(run, {kPicture, kSetPicture, kAddSprite});
            std::erase_if(unset, [&](const auto& field) { return std::ranges::any_of(o.ignore, [&](const auto& r) { return field.first >= r.first && field.first < r.first + r.second; }); });
            EXPECT_LE(unset.size(), most_ignored) << "too much is unset to prove anything";
            std::ranges::copy(unset, std::back_inserter(o.ignore));
            const Comparison c = native.compare(run, o);
            EXPECT_TRUE(c) << o.ignore.size() << " ignored: " << c << first_difference();
        });
    }
};
} // namespace

TEST_F(ToolkitScripts, Texts) {
    script([] {
        constexpr const char* kTexts[] = {
            "", "One", "Two words", "A rather long text that has to be broken into several lines because it does not fit\nand a second paragraph\n\nand a third one",
            "{TEXT}Plain text after the head, long enough for two or three lines of the element that shows it here.\nNext paragraph.\n",
            "{HEAD 20,4,255}{DEF 1,VERDANA10.fnt}{DEF 2, TIMES14.fnt}{TEXT}\nFirst {F1}larger{F0} and {C255,0,0}red{C0,0,255} blue words with a few more of them.\n{AC}In the middle\n{AR}At the right side\n{AL}Left again\n{ED}A point with a text that needs more than one line, because it is long\n{E}only indented, also with a longer text for a second line\n{ED1}Other\nEnd",
            "{head 15,2,65280}{text}lower case marks {f2}no such font {c1,2,3}dark {f9} nine {al} {ac}\n{ar}right\n{ed}\n{ed}twice\n\n\nlast{-}word di{-}vi{-}ded",
            "{TEXT}{AC}Don{-}au{-}dampf{-}schiff{-}fahrts{-}ge{-}sell{-}schaft and an{-}oth{-}er one that is di{-}vid{-}ed over{-}and{-}over{-}again\n{E 1}x {unknown} {C} {F} {A}y",
            "{DEF 1,MISSING.fnt}{HEAD 5,90,7}{TEXT}{F1}Font that is missing{F3}\n{ED}huge bullet\n", "{TEXT}\n\n{ED}{ED}\n{TEXT}", "no end {TEXT"};
        const addr w = window();
        int id = 1;
        for (const char* t : kTexts) for (const int width : {0, 90, 260}) for (const int align : {0, 1, 2}) {
            if (!width && std::strchr(t, '{')) continue;            // the original never comes back when not even one character fits
            record_call(0x52f850, w, {u(id), u(10 + align * 230), 20, text(kFont, 0x300), text(std::strchr(t, '{') ? "" : t)});
            thiscall(0x52f9d0, w, {u(id), u(align), u(width), u(width ? 150 : 0), u(id % 3)});
            thiscall(0x52f9b0, w, {u(id), text(t)});
            thiscall(0x52f910, w, {u(id), 0x20ff80});
            if (id % 4 == 0) thiscall(0x52fa20, w, {u(id), u(id / 4 % 3)});
            record_call(0x52f930, w, {u(id)});
            const uint32_t lines = record_call(0x52f950, w, {u(id)});
            record_call(0x52f970, w, {u(id)});
            step();
            for (const int first : {1, 3, int(lines), -2, 0}) { thiscall(0x52f990, w, {u(id), u(first)}); step(); }
            record(u(id));
            thiscall(0x52f9b0, w, {u(id), text("other")});
            thiscall(0x52f9b0, w, {u(id), text(t)});
            step();
            if (align == 2) for (int i = 0; i < 3; ++i) record_call(0x5311a0, w, {u(id - i)});
            ++id;
        }
        record_call(0x52f850, w, {500, 10, 10, text("MISSING.fnt", 0x300), text("no font")});
        record_call(0x52f850, w, {501, 10, 10, text(kFont, 0x300), text("printed")});
        guest::call(0x52f080, {w, 501, text("%d of %s, %5.2f", 0x380), 12, text("many"), 0, 0x3ff80000});
        step();
    });
}
TEST_F(ToolkitScripts, Canvas) {
    script([] {
        const addr w = window();
        const addr c = record_call(0x531c60, w, {1, 20, 20, 300, 200, 16});
        thiscall(0x521ae0, c, {buffer + 0x100, buffer + 0x104}); results(0x100, 2);
        record_call(0x521b10, c, {});
        record_call(0x531cf0, w, {1});
        for (int i = -40; i < 340; i += 23) {
            thiscall(0x521740, c, {u(i), 5, u(300 - i), 190, u(i * 3001)});
            thiscall(0x521740, c, {u(i), u(100), u(i + 30), u(100 - i % 7), u(i * 70001)});
            thiscall(0x521a50, c, {u(i), u(i / 2), u(i + 15), u(i / 2 + 9), 0xff8000});
            if (i >= 0 && i < 280) thiscall(0x5219a0, c, {u(i), u(i / 2), u(i + 12), u(i / 2 + 6), u(0x30ff * i)});
        }
        thiscall(0x521740, c, {10, 10, 10, 10, 255});
        step();
        for (int size = 0; size < 24; ++size) {
            const addr brush = record_call(0x521bc0, c, {u(0xff0010 + size), u(size)});
            thiscall(0x521790, c, {u(size * 9), 30, u(150 + size), u(170 - size), brush});
            thiscall(0x521790, c, {u(-size), u(size), 40, u(size), brush});
            if (!brush) continue;
            record(ref<gui::Brush>(brush).kind);
            thiscall(0x521da0, 0, {brush});
        }
        thiscall(0x521da0, 0, {0});
        step();
        for (int y = 0; y < 200; y += 13) for (int x = 0; x < 300; x += 11) record(thiscall(0x521630, c, {u(x), u(y)}) != 0);
        thiscall(0x521b30, c);
        // A function of the game draws it again and again, until it returns 0.
        static uint32_t calls;
        calls = 0;
        const addr draw = guest::make_thunk("draw", [](guest::Call& a) {
            record(a.args[1]);
            thiscall(0x521380, a.args[0]);
            thiscall(0x521740, a.args[0], {0, calls * 7, 299, 100, 0xffffff});
            a.r.eax = ++calls < 6;
        }, 0);
        thiscall(0x521b40, c, {0, draw, 77});
        for (int i = 0; i < 12; ++i) step(17);
        calls = 0;
        thiscall(0x521b40, c, {0, draw, 78});
        thiscall(0x521b40, c, {0, draw, 79});
        for (int i = 0; i < 3; ++i) step(100);
        thiscall(0x521b90, c);
        step(100);
        record_call(0x531c60, w, {2, 350, 20, 0, 0, 16});
        record_call(0x531c60, w, {3, 350, 20, 100, 100, 16});
        thiscall(0x521b40, element(w, 3), {0, draw, 80});
        step();
        for (const int id : {1, 2, 3}) record_call(0x5311a0, w, {u(id)});
        step();
    });
}
TEST_F(ToolkitScripts, Setters) {
    script([] {
        const addr w = window(), font = text(kFont, 0x300), x = buffer + 0x100;
        thiscall(0x52f5b0, w, {1, 10, 10, text("R_INFO__00.spr"), 1, 0});
        thiscall(0x52f5b0, w, {2, 60, 10, text("R_BILANZ__00.spr"), 0, 1});
        thiscall(0x52f690, w, {3, 10, 60, font, text("Text button", 0x500), 1, text("TEXTPB01__00.spr")});
        thiscall(0x52f690, w, {4, 10, 90, font, text("Another", 0x500), 0, text("TEXTPB05__00.spr")});
        record_call(0x52f690, w, {5, 10, 90, text("MISSING.fnt", 0x380), text("Another", 0x500), 0, 0});
        thiscall(0x52f850, w, {6, 10, 120, font, text("Text", 0x500)});
        thiscall(0x52fa40, w, {7, 10, 150, font, text("Input", 0x500), 120});
        record_call(0x52fa40, w, {8, 10, 150, text("MISSING.fnt", 0x380), text("Input", 0x500), 120});
        for (const int style : {0, 1}) for (const int vertical : {0, 1}) for (const int length : {40, 180})
            thiscall(0x52fc00, w, {u(10 + style * 4 + vertical * 2 + length / 180), u(200 + style * 160 + (length > 50 ? 60 : 0)), u(30 + vertical * 80), u(length), text(vertical ? "SL01_00.spr" : style ? "SC_00.spr" : "SL02_00.spr"), u(style), u(vertical)});
        for (int id = 10; id < 18; ++id) record_place(w, id);
        thiscall(0x531850, w, {30, 400, 300, text("R_MANAGER__00.spr")});
        record_call(0x531850, w, {31, 400, 300, text("MISSINGPICTURE.spr")});
        step();
        for (const int down : {1, 5, 0}) { thiscall(0x52ff50, w, {1, u(down)}); thiscall(0x52f800, w, {3, u(down)}); step(); }
        thiscall(0x52ff80, w, {2});
        for (const int id : {1, 3, 7, 14, 30}) { record_call(0x52f0d0, w, {u(id)}); record_call(0x52ff30, w, {u(id)}); record_call(0x52fef0, w, {u(id)}); }
        thiscall(0x52f750, w, {3, 0xff, 0xff00, 0xff0000});
        for (const int align : {0, 1, 2}) for (const int offset : {-100, 0, 4}) { thiscall(0x52f7a0, w, {4, u(align), 120, 24, 0, u(offset)}); step(); record_place(w, 4); }
        thiscall(0x52f830, w, {4, text("New text")});
        for (const addr f : {0x52fb40u, 0x52fb60u, 0x52fb80u, 0x52fba0u}) thiscall(f, w, {7, 0x4080ff});
        for (int allowed = 0; allowed < 8; ++allowed) {
            thiscall(0x52fb00, w, {7, u(allowed)});
            record_call(0x52fb20, w, {7});
            thiscall(0x52fbc0, w, {7, text(allowed % 2 ? "" : "12ab")});
            call(0x524fd0, {w, 7});
            for (const int key : {int('1'), int('a'), int('Z'), int('.'), int(' '), 0xe4, 0x25, 8, 0x24, 0x2e, 0x23, int('-'), 13}) input(InputMessage::kCharacter, u(key));
            step();
            const uint32_t typed = record_call(0x52fbe0, w, {7});
            for (const char* t = guest::ptr<char>(typed); *t; ++t) record(uint32_t(*t));
        }
        for (int id = 10; id < 18; ++id) {
            ref<std::array<uint32_t, 3>>(buffer + 0x20) = {0xff, id % 2 ? 0xff000000 : 0xff00, 0xff0000};
            thiscall(0x52fcc0, w, {u(id), buffer + 0x20});
            thiscall(0x52fce0, w, {u(id), u(id % 2)});
            for (const auto& [first, last] : {std::pair{0, 50}, {50, 0}, {-20, 20}}) for (const int reversed : {0, 1}) {
                thiscall(0x52fd00, w, {u(id), u(first), u(last), u(reversed)});
                for (const int value : {first, last, (first + last) / 2 + 3, 1000}) {
                    thiscall(0x52fd70, w, {u(id), u(value), 0});
                    record_call(0x52fd90, w, {u(id), 0});
                    step();
                    record_place(w, id);
                }
            }
            thiscall(0x52fdb0, w, {u(id), 6, text("%d %%")});
            thiscall(0x52fd70, w, {u(id), 17, 0});
            record_place(w, id);
            if (id < 14) for (int along = 0; along < 200; along += 15) {
                const auto& a = ref<gui::Element>(element(w, id)).area;
                const sim::Point p{50 + std::min(a.left + (id & 2 ? 4 : along), 690), 40 + std::min(a.top + (id & 2 ? along : 4), 490)};
                mouse(InputMessage::kLeftDown, p);
                step(300);
                mouse(InputMessage::kMouseMove, {p.x + 9, p.y + 5});
                step(300);
                mouse(InputMessage::kLeftUp, {p.x + 9, p.y + 5});
                step();
            }
        }
        for (int turn = 0; turn < 9; ++turn) { thiscall(0x531960, w, {30, u(turn)}); step(); }
        thiscall(0x531960, w, {30, 0});
        record_call(0x531980, w, {30}); record_call(0x5319a0, w, {30}); record_call(0x531b90, w, {30, x});
        thiscall(0x531910, w, {30, text("R_INFO__00.spr")});
        thiscall(0x531910, w, {30, text("MISSINGPICTURE.spr")});
        for (const addr f : {0x531980u, 0x5319a0u}) record_call(f, w, {1});     // no picture
        record_call(0x5317b0, w, {32, 300, 300, ref<uint32_t>(element(w, 30) + 0x94), 0});
        record_call(0x531670, w, {1}); step();
        ref<sim::Point>(x) = {11, 22};
        thiscall(0x531dd0, w, {x, x + 4}); results(0x100, 2);
        thiscall(0x531df0, w, {x, x + 4}); results(0x100, 2);
        for (const int wrong : {1, 999}) { record_call(0x52fbe0, w, {u(wrong)}); record_call(0x52f950, w, {u(wrong)}); record_call(0x531620, w, {u(wrong), 0}); record_call(0x531570, w, {u(wrong), x, x + 4}); record_call(0x531780, w, {u(wrong)}); record_call(0x531400, w, {u(wrong), 3, 3}); record_call(0x5314a0, w, {u(wrong), x, x + 4}); record_call(0x5314f0, w, {u(wrong), x}); record_call(0x5311a0, w, {u(wrong)}); }
        for (const int at : {-1, 0, 3, 500}) record_call(0x5312f0, w, {u(at), x});
        for (const int at : {5, 1, 900, 0}) { thiscall(0x531d10, w, {30, u(std::min<int>(at, int(thiscall(0x5312e0, w)) - 1))}); step(); }
        step();
    }, 120);
}
TEST_F(ToolkitScripts, Groups) {
    script([] {
        const addr w = window(), font = text(kFont, 0x300), ids = buffer + 0x200;
        for (int i = 0; i < 12; ++i) thiscall(0x52f5b0, w, {u(100 + i), u(10 + i * 50), 10, text("R_INFO__00.spr"), 1, u(i == 7)});
        for (int i = 0; i < 4; ++i) thiscall(0x52fa40, w, {u(200 + i), 10, u(100 + i * 30), font, text("Input"), 120});
        for (int i = 0; i < 3; ++i) thiscall(0x52f850, w, {u(300 + i), 300, u(100 + i * 30), font, text("Text")});
        for (int i = 0; i < 4; ++i) thiscall(0x52f690, w, {u(400 + i), 10, u(300 + i * 30), font, text("Switch"), 1, 0});
        for (int i = 0; i < 12; ++i) thiscall(ref<addr>(ref<addr>(element(w, 100 + i)) + 0xc), element(w, 100 + i), {u(int(Message::SetMode)), 1, 0});
        record(guest::call(0x532330, {w, 0, 4, 100, 101, 102, 103}));
        record(guest::call(0x532330, {w, 1, 4, 104, 105, 106, 0xffffffff}));
        record(guest::call(0x532330, {w, 0, 0, 104}));
        ref<std::array<int32_t, 4>>(ids) = {300, 301, 302, -1};
        record_call(0x532400, w, {2, 4, ids});
        ref<std::array<int32_t, 4>>(ids) = {200, 201, 202, 203};
        record_call(0x532400, w, {3, 4, ids});
        record_call(0x532400, w, {3, 0, ids});
        record(guest::call(0x532330, {w, 0, 4, 400, 401, 402, 403}));
        record(guest::call(0x532330, {w, 1, 3, 107, 108, 109}));
        step();
        const auto click = [&](int id) {
            const auto& a = ref<gui::Element>(element(w, id)).area;
            const sim::Point p{50 + (a.left + a.right) / 2, 40 + (a.top + a.bottom) / 2};
            mouse(InputMessage::kMouseMove, p); mouse(InputMessage::kLeftDown, p); step(); mouse(InputMessage::kLeftUp, p); step();
            for (int i = 0; i < 12; ++i) record(u(ref<gui::Element>(element(w, 100 + i)).locked));
        };
        for (const int id : {101, 101, 103, 100, 104, 104, 105, 106, 107, 108, 110, 401, 403, 403, 200}) click(id);
        for (int i = 0; i < 6; ++i) { input(InputMessage::kCharacter, 9); input(InputMessage::kCharacter, u('a' + i)); step(); }
        thiscall(0x532a30, w, {101, 'a'}); thiscall(0x532a30, w, {101, 'a'}); thiscall(0x532a30, w, {102, 'a'}); thiscall(0x532a30, w, {110, 27});
        input(InputMessage::kCharacter, 27); input(InputMessage::kKeyDown, 'a');
        step();
        for (const int number : {1, 0, 40}) record_call(0x5324c0, w, {u(number)});
        click(102);
        record_call(0x5311a0, w, {301});
        thiscall(0x532520, w);
        click(103);
    }, 60);
}
TEST_F(ToolkitScripts, MenuSystem) {
    script([] {
        const auto changed = [] { const auto& m = ref<gui::MenuSystem>(menu); record(u(m.changed.left)); record(u(m.changed.top)); record(u(m.changed.right)); record(u(m.changed.bottom)); };
        const addr a = window(50, 40, 300, 300), b = window(200, 100, 300, 300);
        const uint32_t c = call(0x523c90, {text("BG002.tga"), recorder}), d = call(0x523bb0, {100, 100, text("R_MANAGER__00.spr"), recorder});
        record(c); record(d);
        for (const uint32_t n : {c, d}) { call(0x523d60, {n}); step(); }
        record(call(0x528040, {c, buffer + 0x100})); results(0x100, 1);
        thiscall(0x52f850, a, {1, 10, 10, text(kFont, 0x300), text("in the first window")});
        thiscall(0x52f850, b, {1, 10, 10, text(kFont, 0x300), text("in the second window")});
        const addr number_a = guest::call(0x5260e0, {a}), number_b = guest::call(0x5260e0, {b});
        record(guest::call(0x5260e0, {0}));
        for (const uint32_t n : {number_a, c, number_a, number_b, d, 77u}) for (const addr f : {0x527ee0u, 0x527f80u}) { call(f, {n}); step(); }
        for (const uint32_t n : {c, c, number_b, 99u}) { call(0x523f10, {n}); changed(); step(); call(0x523d60, {n}); changed(); step(); }
        call(0x523f10, {c});
        call(0x526d30, {10, 20, 300, 200}); call(0x526d30, {5, 50, 200, 400}); changed();
        for (const auto* m = &ref<gui::MenuSystem>(menu); const int left : {30, 500, 1}) {
            ref<sim::Rect>(buffer + 0x120) = {left, m->count, left + 40, 60};
            call(0x526dc0, {buffer + 0x120}); changed();
        }
        step();
        ref<sim::Rect>(buffer + 0x120) = {20, 20, 60, 50};
        for (const uint32_t inside : {0u, 1u}) { thiscall(0x5321f0, a, {buffer + 0x120, inside}); step(); }
        ref<sim::Rect>(buffer + 0x120) = {900, 20, 960, 50};
        thiscall(0x5321f0, a, {buffer + 0x120, 0});
        thiscall(0x532310, a, {end_recorder, 1234});
        // Only one window gets the mouse.
        call(0x526cf0, {b});
        for (const sim::Point p : {sim::Point{70, 60}, {300, 300}, {790, 590}}) { mouse(InputMessage::kMouseMove, p); mouse(InputMessage::kLeftDown, p); mouse(InputMessage::kLeftUp, p); mouse(InputMessage::kRightDown, p); mouse(InputMessage::kRightUp, p); step(); }
        call(0x526d00, {});
        for (const sim::Point p : {sim::Point{70, 60}, {300, 300}, {790, 590}}) { mouse(InputMessage::kMouseMove, p); mouse(InputMessage::kLeftDown, p); mouse(InputMessage::kLeftUp, p); mouse(InputMessage::kRightDown, p); mouse(InputMessage::kRightUp, p); step(); }
        // The background and the whole screen
        const addr image = guest::call(0x54e221, {0x11c});
        thiscall(0x537230, image, {800, 600, 2});
        thiscall(0x537390, image, {context, 0, 0});
        call(0x523900, {image}); step();
        call(0x526d30, {10, 20, 300, 200}); step();
        call(0x5238c0, {}); call(0x5238c0, {}); step();
        call(0x526e50, {}); changed(); step();
        call(0x526d10, {0}); step();
        ref<gui::MenuSystem>(menu).changed_all = 1; step();
        // Hints
        record(thiscall(0x52e8e0, ref<addr>(menu + 0x244), {}));
        call(0x5272d0, {15, 25});
        call(0x5272a0, {text("VERDANA10.fnt")}); record(call(0x5272c0, {}));
        thiscall(0x531f50, a, {1, text("A long hint that reaches the end\nof the screen\nwith three lines")});
        for (const auto& [x, y] : {std::pair{50, 40}, {500, 300}, {200, 295}}) {
            thiscall(0x531400, a, {1, u(x % 250), u(y % 250)});
            const sim::Point p{50 + x % 250 + 5, 40 + y % 250 + 5};
            mouse(InputMessage::kMouseMove, p); step(5000); step(5000); step();
            mouse(InputMessage::kLeftDown, p); step(); mouse(InputMessage::kMouseMove, {p.x + 1, p.y}); step(5000); mouse(InputMessage::kLeftUp, p); step();
        }
        call(0x5272a0, {text("")});
        for (const addr w : {b, a}) { call(0x526700, {w}); step(); }
        call(0x526700, {buffer});
        call(0x526700, {call(0x528040, {c, 0})}); call(0x526700, {call(0x528040, {d, 0})}); step();
    }, 60);
}
TEST_F(ToolkitScripts, Cursor) {
    script([] {
        const addr w = window();
        thiscall(0x52f5b0, w, {1, 10, 10, text("R_INFO__00.spr"), 1, 0});
        const auto look = [] { record(call(0x527aa0, {})); record(call(0x527ab0, {})); call(0x527ad0, {buffer + 0x100, buffer + 0x104}); results(0x100, 2); };
        look();
        call(0x527a10, {1, 0, 0});
        record(call(0x527950, {text("MISSING.spr")}));
        for (const char* name : {"zutaten\\ZA01A_00.spr", "zutaten\\ZA02A_00.spr"}) {
            record(call(0x527950, {text(name)}));
            call(0x527a10, {1, u(-20), u(-10)}); look(); step();
            for (const sim::Point p : {sim::Point{100, 100}, {105, 103}, {1, 1}, {799, 599}, {400, 300}}) { mouse(InputMessage::kMouseMove, p); call(0x526d30, {0, 0, 800, 600}); step(); look(); }
            for (const auto& [turn, checkered] : {std::pair{1, 0}, {2, 0}, {3, 1}, {3, 0}, {7, 1}, {0, 0}}) { call(0x527a80, {u(turn), u(checkered)}); step(); look(); }
            call(0x527a10, {1, u(gui::Cursor::kKeep), u(gui::Cursor::kKeep)}); step();
            call(0x527a10, {0, 0, 0}); step(); look();
            call(0x527a80, {1, 0});
            call(0x527a10, {1, 5, 5}); step();
        }
        // With a place: what add_input() does on a full screen
        const addr cursor = ref<addr>(menu + 0x8310);
        for (const sim::Point p : {sim::Point{300, 200}, {303, 205}, {500, 400}}) { record_call(0x51ebf0, cursor, {context, u(p.x), u(p.y), buffer + 0x100}); results(0x100, 4); }
        record_call(0x51eb50, cursor, {context, buffer + 0x100}); results(0x100, 4);
        record_call(0x51ebf0, cursor, {context, 10, 10, buffer + 0x100}); results(0x100, 4);
        call(0x527a50, {}); call(0x527a50, {}); step(); look();
    });
}
TEST_F(ToolkitScripts, Queues) {
    script([] {
        const addr w = window(), font = text(kFont, 0x300);
        thiscall(0x52f5b0, w, {1, 10, 10, text("R_INFO__00.spr"), 1, 0});
        thiscall(0x52fa40, w, {2, 10, 100, font, text("Input"), 120});
        const auto add = [](int order, int message, uint32_t first, uint32_t second) { call(0x525cf0, {u(order), u(message), first, second}); };
        const auto ring = [] { const auto& m = ref<gui::MenuSystem>(menu); for (int i = m.input_first; i != m.input_end; i = (i + 1) & 1023) { record(u(m.input[i].message)); record(m.input[i].first); record(m.input[i].second); } record(u(m.input_end)); };
        for (int i = 0; i < 5; ++i) for (const int order : {0, 1}) {
            for (const int m : {0x200, 0x201, 0x202, 0x202, 0x204, 0x205, 0x205, 0x100, 0x102, 0x104, 0x20a, 0}) add(order, m, u('a' + i), u(i * 0x10001 + 0x200030));
            ring();
            for (const auto& [keys, mouse_too] : {std::pair{0, 0}, {i % 2, i / 2 % 2}}) { call(0x528090, {u(keys), u(mouse_too)}); ring(); }
        }
        for (int i = 0; i < 70; ++i) step();
        ring();
        for (int i = 0; i < 1100; ++i) add(1, 0x100, u(i), 0);
        ring();
        call(0x528090, {1, 1});
        ref<gui::MenuSystem>(menu).input_first = ref<gui::MenuSystem>(menu).input_end;
        for (const auto& [drops, tells] : {std::pair{0, 0}, {1, 1}, {1, 0}}) { add(1, 0x200, 0, 0x300030); add(1, 0x102, 'q', 0); call(0x527e20, {100, 120, u(drops), u(tells)}); ring(); step(); step(); }
        input(InputMessage::kRemoveElement, w, 1); step();
        input(InputMessage::kSystemKeyDown, 'X'); input(InputMessage::kSystemKeyDown, 's'); input(InputMessage::kSystemKeyDown, 'b'); input(0x300, 1, 2); step();
        // The messages to handlers
        const auto post = [&](addr window, int id, int note, uint32_t value) { call(0x525bc0, {recorder, window, u(id), u(note), value}); };
        for (int i = 0; i < 40; ++i) post(w, i % 3, i % 2 ? 35 + i % 4 : i, u(i % 5));
        for (int i = 0; i < 4; ++i) post(w, 1, -100, 7);
        step();
        for (int i = 0; i < 1100; ++i) post(w, i, 1, 0);
        step();
        post(w, 1, 1, 1); call(0x528160, {}); step();
        record(call(0x528190, {30, 31})); step();
        call(0x527940, {0}); record(call(0x528190, {30, 31})); input(InputMessage::kCharacter, 'k'); step();
        call(0x527940, {recorder});
        call(0x5281f0, {0}); mouse(InputMessage::kLeftDown, {110, 60}); mouse(InputMessage::kLeftUp, {110, 60}); call(0x5281f0, {recorder});
        ref<gui::MenuSystem>(menu).tells_moves = 1;
        for (int i = 0; i < 4; ++i) { mouse(InputMessage::kMouseMove, {100 + i * 200, 50 + i * 100}); step(); }
        ref<gui::MenuSystem>(menu).tells_moves = 0;
        // Closing a window that still has messages, from the handler of another
        post(w, 1, 40, 1); post(0, 1, 40, 2);
        thiscall(0x532310, w, {end_recorder, 99});
        call(0x524fd0, {w, 2}); step();
        call(0x524fd0, {0, 2});
        call(0x526700, {w});
        step();
    });
}
TEST_F(ToolkitScripts, PicturesAndFonts) {
    script([] {
        const addr r = buffer + 0x100;
        const auto load = [&](const char* name, int required) { ref<gui::PictureRef>(r) = {}; record(call(0x527580, {text(name), u(required), r})); results(0x100, 17); };
        for (int round = 0; round < 2; ++round) {
            for (const char* n : {"R_INFO__00.spr", "r_info__00.SPR", "R_INFO__01.spr", "zutaten\\ZA01A_00.spr", "A_MISSING_PICTURE.spr", "R_BILANZ__00.spr", "R_WERBUNG__00.spr"}) load(n, 0);
            for (int i = 0; i < 130; ++i) { char n[40]; std::snprintf(n, sizeof n, "zutaten\\ZA%02dA_%02d.spr", i / 8 + 1, i % 8); load(n, 0); }
            for (const char* n : {"R_INFO__00.SPR", "ZA01A_00.SPR", "NOT_LOADED.SPR", "R_WERBUNG__00.SPR"}) { std::strcpy(ref<gui::PictureRef>(r).name, n); call(0x5277d0, {r}); }
            call(0x527850, {});
        }
        const addr font = call(0x527090, {text("VERDANA16.fnt")});
        record(font);
        record(call(0x527090, {text("fonts\\verdana16.FNT")})); record(call(0x527090, {text("TIMESFONT")})); record(call(0x527090, {text("MISSING.fnt")}));
        for (int i = 0; i < 4; ++i) call(0x5271d0, {font});
        call(0x5271d0, {0});
        record(call(0x526480, {text("MISSING_OUTL")}));
        record(call(0x526480, {text("REQUEST_OUTL")}));
        record(call(0x526590, {}));
        step();
    });
}
TEST_F(ToolkitScripts, Boxes) {
    script([] {
        const auto key = [](uint32_t k) { call(0x525cf0, {1, 0x102, k, 0}); };
        const auto click = [](int x, int y) { for (const uint32_t m : {0x200u, 0x201u, 0x202u}) call(0x525cf0, {1, m, 0, u(x) | u(y) << 16}); };
        window();
        step();
        key(13); record(guest::call(0x526870, {menu, text("Printed %d, %s\nsecond line", 0x380), 5, text("five")}));
        const addr yes = text("Yes", 0x500), no = text("No, not at all", 0x520), later = text("Later", 0x540);
        for (const uint32_t k : {13u, 27u}) {
            key('x'); key(k); record(guest::call(0x5268c0, {menu, text("One question, one answer"), 1, yes}));
            key(k); record(guest::call(0x5268c0, {menu, text("A question\nwith three lines\n\nand two answers"), 2, yes, no}));
        }
        click(400, 325); click(300, 325); click(500, 325); click(360, 330);
        record(guest::call(0x5268c0, {menu, text("Three answers and a long question in one line"), 3, yes, no, later}));
        ref<gui::MenuSystem>(menu).box_is_open = 1;
        record(guest::call(0x526870, {menu, text("Not now", 0x380)}));
        ref<gui::MenuSystem>(menu).box_is_open = 0;
        ref<gui::MenuSystem>(menu).input_first = ref<gui::MenuSystem>(menu).input_end;
        step();
    }, 60);
}
TEST_F(ToolkitScripts, Animations) {
    script([] {
        const addr w = window();
        int id = 1;
        for (const char* n : {"KAKANIM.ani", "KOPFIBIG.ani", "MINSYM.ani", "MISSING.ani"}) { record_call(0x531a50, w, {u(id), u(20 + id * 100), 50, text(n)}); ++id; }
        for (int i = 1; i < 4; ++i) {
            step(60);
            record(thiscall(ref<addr>(ref<addr>(element(w, i)) + 0xc), element(w, i), {u(int(Message::IsPressed)), 0, 0}));
            thiscall(0x531b70, w, {u(i), 0});
            for (int s = 0; s < 40; ++s) step(35);
            record_call(0x531b90, w, {u(i), buffer + 0x100}); results(0x100, 1);
            thiscall(0x531b50, w, {u(i)});
            step(250); step(250);
        }
        const addr set = ref<addr>(element(w, 1) + 0x54);
        record_call(0x5319c0, w, {10, 300, 200, set});
        thiscall(0x531b70, w, {10, 0}); step(120); step(120);
        // A timer of the game on any element
        thiscall(0x52f850, w, {11, 10, 10, text(kFont, 0x300), text("tick")});
        thiscall(0x520f30, element(w, 11), {timer_recorder, 55}); step(); thiscall(0x520f30, element(w, 11), {timer_recorder, 56}); step();
        thiscall(0x520c20, element(w, 11), {40, 40}); step();
        thiscall(0x520c20, element(w, 11), {40, 40}); step();
        for (const int i : {10, 1, 11}) record_call(0x5311a0, w, {u(i)});
        step(200);
    }, 60);
}
// The film library reads ahead in a thread of its own and measures how long that takes. For the test it gets the script's clock, and
// its memory in one place that is not compared: only what it does for the game counts.
struct FilmLibrary {
    static constexpr uint32_t kBytes = 48 << 20;
    static inline addr memory;
    static inline uint32_t used;
    static inline int64_t per_second;
    static addr allocate(uint32_t bytes) { const addr at = (memory + used + 4095) & ~4095u; used = at + bytes - memory; if (used > kBytes) std::abort(); return at; }
    static std::vector<std::pair<addr, uint32_t>> own_memory() {
        const guest::Module* const library = guest::find_module("binkw32");
        memory = guest::alloc_pages(kBytes);
        return {{memory, kBytes}, {library->base, library->size}};
    }
    static void begin() {
        used = 0;
        guest::call(guest::find_export("kernel32", "QueryPerformanceFrequency"), {memory});
        per_second = ref<int64_t>(memory);
        const guest::Module* const library = guest::find_module("binkw32");
        const auto replace = [&](const char* dll, const char* name, addr with) {
            const addr real = guest::find_export(dll, name);
            for (addr slot = library->base; slot < library->base + library->size; slot += 4) if (ref<addr>(slot) == real) ref<addr>(slot) = with;
        };
        replace("winmm", "timeGetTime", ref<addr>(0x55c294));
        replace("kernel32", "QueryPerformanceCounter", guest::stdcall_thunk<count>("counter"));
        replace("kernel32", "HeapAlloc", guest::stdcall_thunk<+[](uint32_t, uint32_t, uint32_t bytes) { return allocate(bytes); }>("allocate"));
        replace("kernel32", "VirtualAlloc", guest::stdcall_thunk<+[](uint32_t, uint32_t bytes, uint32_t, uint32_t) { return allocate(bytes); }>("allocate"));
        replace("kernel32", "HeapFree", guest::stdcall_thunk<+[](uint32_t, uint32_t, uint32_t) { return 1u; }>("free"));
        replace("kernel32", "VirtualFree", guest::stdcall_thunk<+[](uint32_t, uint32_t, uint32_t) { return 1u; }>("free"));
        replace("kernel32", "HeapReAlloc", guest::stdcall_thunk<+[](uint32_t, uint32_t, uint32_t, uint32_t) -> uint32_t { std::abort(); }>("allocate"));
    }
    static inline uint32_t (*clock)();
    static uint32_t count(int64_t* c) { *c = int64_t(clock()) * per_second / 1000; return 1; }
};
TEST_F(ToolkitScripts, Films) {
    FilmLibrary::clock = [] { return now; };
    script([] {
        FilmLibrary::begin();
        const addr w = window();
        for (const int doubled : {0, 1}) record_call(0x531bb0, w, {u(1 + doubled), u(10 + doubled * 200), 10, text("intro_money_s.bik"), u(doubled)});
        record_call(0x531bb0, w, {3, 10, 300, text("missing.bik"), 0});
        step();
        const auto tell = [&](Message m, int v = 0) { for (const int id : {1, 2, 3}) record(thiscall(ref<addr>(ref<addr>(element(w, id)) + 0xc), element(w, id), {u(int(m)), u(v), 0})); };
        tell(Message::FilmSummary);
        thiscall(0x531c40, w, {1, 1});
        thiscall(0x531c40, w, {2, 0});
        for (int i = 0; i < 12; ++i) { step(40); tell(Message::IsPressed); }
        tell(Message::PauseFilm); step(); tell(Message::IsPressed); tell(Message::ContinueFilm); step(); tell(Message::StopFilm); step(); tell(Message::IsPressed); tell(Message::GetContent);
        for (const int id : {1, 3, 2}) record_call(0x5311a0, w, {u(id)});
        step();
    }, 60, FilmLibrary::own_memory);
}

// Two windows with everything in them, one over the other, and a player without a plan. The same numbers for both copies.
struct Play {
    uint32_t state;
    int32_t next(int32_t below) { state = state * 1664525 + 1013904223; return int32_t((state >> 8) % uint32_t(below)); }
    template <size_t N> int32_t of(const int32_t (&choices)[N]) { return choices[next(int32_t(N))]; }
};
class ToolkitPlay : public ToolkitScripts, public testing::WithParamInterface<uint32_t> {
protected:
    static inline uint32_t seed;
    static addr full_window(int x, int y) {
        const addr w = window(x, y, 420, 380), font = text(kFont, 0x300);
        const auto file = [](const char* name) { return text(name); };
        for (int i = 0; i < 6; ++i) thiscall(0x52f5b0, w, {u(1 + i), u(10 + i * 45), 10, file("R_INFO__00.spr"), u(i % 2), u(i == 2)});
        for (int i = 0; i < 4; ++i) thiscall(0x52f690, w, {u(11 + i), u(10 + i * 95), 50, font, text(i % 2 ? "Yes" : "A longer one", 0x500), u(i / 2), file("TEXTPB01__00.spr")});
        for (int i = 0; i < 3; ++i) thiscall(0x52f850, w, {u(21 + i), u(10 + i * 130), 80, font, text(i ? "Some text to read" : "17", 0x500)});
        for (int i = 0; i < 3; ++i) thiscall(0x52fa40, w, {u(31 + i), u(10 + i * 130), 110, font, text(i ? "edit" : "", 0x500), u(60 + i * 30)});
        for (int i = 0; i < 4; ++i) thiscall(0x52fc00, w, {u(41 + i), u(10 + i * 100), u(i == 3 ? 150 : 150 + i * 30), 90, file(i == 3 ? "SL01_00.spr" : i == 2 ? "SC_00.spr" : "SL02_00.spr"), u(i == 2), u(i == 3)});
        thiscall(0x531850, w, {51, 10, 250, file("R_MANAGER__00.spr")});
        thiscall(0x531a50, w, {52, 60, 250, file("KAKANIM.ani")});
        thiscall(0x531c60, w, {61, 150, 250, 100, 80, 16});
        thiscall(0x52fdb0, w, {41, 21, text("%d")});
        for (int i = 0; i < 6; ++i) thiscall(0x531fb0, w, {u(1 + i), 1, text("help")});
        for (const int id : {1, 11, 41, 51}) thiscall(0x531f50, w, {u(id), text("A hint")});
        guest::call(0x532330, {w, 0, 3, 1, 2, 3}); guest::call(0x532330, {w, 1, 2, 13, 14}); guest::call(0x532330, {w, 3, 3, 31, 32, 33});
        for (const auto& [id, key] : {std::pair{4, 'a'}, {11, 13}, {31, 'b'}}) thiscall(0x532a30, w, {u(id), u(key)});
        // A sprite that belongs to the element
        const addr sprite = guest::call(0x54e221, {0x50});
        thiscall(0x53c710, sprite, {30, 30, 0, 16, 0});
        thiscall(0x53d6c0, sprite, {0x1234});
        thiscall(0x5317b0, w, {53, 260, 250, sprite, 1});
        return w;
    }
    static void play() {
        fill_buffer();
        Play p{seed};
        std::array<addr, 2> windows{full_window(40, 40), full_window(250, 150)};
        constexpr int32_t kIds[] = {1, 2, 3, 4, 5, 6, 11, 12, 13, 14, 21, 22, 23, 31, 32, 33, 41, 42, 43, 44, 51, 52, 53, 61};
        sim::Point at{100, 100};
        for (int i = 0; i < 2500; ++i) {
            const addr w = windows[size_t(p.next(2))];
            const int32_t id = p.of(kIds);
            const addr e = element(w, id);
            const int32_t action = p.next(20);
            record(u(i * 10000 + action * 100 + id));
            switch (action) {
            case 0: case 1: case 2: case 3: case 4:
                if (const auto& a = ref<gui::Element>(e).area; p.next(4)) at = {ref<gui::Window>(w).inside.left + a.left + p.next(std::max(a.right - a.left, 1)), ref<gui::Window>(w).inside.top + a.top + p.next(std::max(a.bottom - a.top, 1))};
                else at = {p.next(800), p.next(600)};
                mouse(InputMessage::kMouseMove, at);
                break;
            case 5: case 6: case 7: mouse(p.next(5) ? InputMessage::kLeftDown : InputMessage::kRightDown, at); break;
            case 8: case 9: case 10: mouse(p.next(5) ? InputMessage::kLeftUp : InputMessage::kRightUp, at); break;
            case 11: case 12: input(p.next(2) ? InputMessage::kCharacter : InputMessage::kKeyDown, u(p.next(3) ? 300 + p.next(13) : p.of({8, 9, 13, 27, 32, 'a', 'b', '1', '7', 'Z', '-', 0xfc}))); break;
            case 13: input(InputMessage::kWheel, u(p.next(2) ? 120 : -120) << 16, u(at.x) | u(at.y) << 16); break;
            case 14: record_call(0x531620, w, {u(id), u(p.next(3) == 0)}); break;
            case 15: record_call(0x5316f0, w, {u(id), u(p.next(4) != 0)}); break;
            case 16: record_call(0x531400, w, {u(id), u(ref<gui::Element>(e).x + p.next(9) - 4), u(ref<gui::Element>(e).y + p.next(9) - 4)}); break;
            case 17: call(0x524fd0, {w, u(p.of({31, 32, 33, 1, 11}))}); break;
            case 18: message(p, e); break;
            default: step(uint32_t(p.of({1, 20, 60, 600, 3000}))); break;
            }
            if (i % 5 == 0) step();
            if (i % 400 == 399) { call(0x527ee0, {guest::call(0x5260e0, {w})}); call(0x523f10, {guest::call(0x5260e0, {windows[0]})}); step(); call(0x523d60, {guest::call(0x5260e0, {windows[0]})}); }
        }
        for (const addr w : windows) {
            for (const int32_t id : {1, 31, 41, 53}) {              // under the mouse, held or with the keyboard
                const auto& a = ref<gui::Element>(element(w, id)).area;
                at = {ref<gui::Window>(w).inside.left + a.left + 4, ref<gui::Window>(w).inside.top + a.top + 4};
                mouse(InputMessage::kMouseMove, at); mouse(InputMessage::kLeftDown, at); step(1000);
                record_call(0x5311a0, w, {u(id)});
                step(100);
            }
            const auto& a = ref<gui::Element>(element(w, 4)).area;
            mouse(InputMessage::kMouseMove, {ref<gui::Window>(w).inside.left + a.left + 4, ref<gui::Window>(w).inside.top + a.top + 4}); step(3000); step();
            call(0x526700, {w});
            step();
        }
    }
    static void fill_buffer() {
        ref<std::array<uint32_t, 3>>(buffer + 0x20) = {0x2040ff, 0xff000000, 0x40ff20};
        for (int i = 0; i < 6; ++i) ref<gui::Format>(buffer + 0x40 + u(i) * 0x10) = {int16_t(i * 25), int16_t(i % 2 * 30), 0, int16_t(i % 3 ? -100 : i), i % 3, i / 2};
        text("12", 0x600); text("A few words more than before", 0x620);
    }
    // Any message to any element, except the ones whose data only the game can make.
    static void message(Play& p, addr e) {
        using enum Message;
        const int32_t number = p.next(4) ? p.next(67) : p.next(5) ? 200 + p.next(24) : 300 + p.next(2);
        const auto m = Message(number);
        const Kind kind = ref<gui::Element>(e).kind;
        uint32_t data = buffer + 0xe0;
        int32_t value = p.next(3) ? p.next(3) : p.next(120);
        switch (m) {
        case MouseMove: case MouseLeave: case LeftPress: case LeftRelease: case RightPress: case RightRelease: ref<sim::Point>(data) = {p.next(700), p.next(560)}; break;
        case SetText: data = buffer + (p.next(2) ? 0x600 : 0x620); break;
        case SetColours: data = buffer + 0x20; break;
        case SetFormat: data = buffer + 0x40 + u(p.next(6)) * 0x10; break;
        case SetValue: case GetValue: data = u(p.next(2)); break;
        case SetState: case SetExactState: value &= 1; break;
        case SetMode: value = p.next(4); break;
        case SetFirst: case SetLast: value = p.next(2) ? 0 : 1 + p.next(99); if (kind == Kind::Slider && value == ref<gui::Slider>(e).last + ref<gui::Slider>(e).first - (m == SetFirst ? ref<gui::Slider>(e).first : ref<gui::Slider>(e).last)) return; break; // both ends the same: a division by 0
        case SetThumbs: case SetPicture: case AttachText: case GetPictures: case SetFirstLine: return;
        case StartAnimation: value = 0; break;
        case Repeat: if (kind == Kind::Slider && !ref<gui::Slider>(e).held_thumb) return; break;        // it never comes back; only sent while the mouse holds it
        default: break;
        }
        record(u(number * 1000 + value));
        record(thiscall(ref<addr>(ref<addr>(e) + 0xc), e, {u(number), u(value), data}));
    }
};
TEST_P(ToolkitPlay, EverythingAtOnce) {
    seed = GetParam();
    script(play, 200);
}
INSTANTIATE_TEST_SUITE_P(Seeds, ToolkitPlay, testing::Range(1u, 9u));

TEST_F(ToolkitScripts, Rest) {
    script([] {
        const addr w = window(), font = text(kFont, 0x300);
        auto& m = ref<gui::MenuSystem>(menu);
        // A window that wants to be told regularly
        auto& timer = ref<gui::Window>(w);
        timer.has_timer = 1; timer.timer_ms = 70; timer.timer_left = 30;
        for (int i = 0; i < 12; ++i) step(25);
        timer.has_timer = 0;
        step(20'000);
        // How long a pass takes
        ref<addr>(0x55c054) = guest::stdcall_thunk<+[](int64_t* c) { static int64_t passed; *c = passed += 5'000'000; return 1u; }>("counter");
        record(call(0x525a10, {1})); record(call(0x525a10, {1}));
        m.counts_per_second = 0; record(call(0x525a10, {1})); m.counts_per_second = 3'000'000'000; record(call(0x525a10, {1}));
        // The surface of a message box, also with one colour
        const auto key = [](uint32_t k) { call(0x525cf0, {1, 0x102, k, 0}); };
        const auto move = [](int x, int y) { for (const uint32_t what : {0x200u, 0x201u, 0x202u, 0x204u, 0x205u}) call(0x525cf0, {1, what, 0, u(x) | u(y) << 16}); };
        const auto colours = std::to_array(m.box.background);
        for (int round = 0; round < 3; ++round) {
            if (round == 1) for (auto& c : m.box.background) c = 0x4080c0;
            if (round == 2) for (int i = 1; i < 4; ++i) m.box.background[i] = 0xff000000;
            for (int x = 280; x < 520; x += 17) move(x, 262 + (x - 280) / 3);
            key(13);
            record(guest::call(0x5268c0, {menu, text("A question for the mouse to walk over"), 2, text("Yes", 0x500), text("No", 0x520)}));
        }
        std::ranges::copy(colours, m.box.background);
        // Drawing with a background when everything has changed
        const addr image = guest::call(0x54e221, {0x11c});
        thiscall(0x537230, image, {800, 600, 2});
        thiscall(0x537390, image, {context, 0, 0});
        call(0x523900, {image});
        m.changed_all = 1; step(); step();
        call(0x5238c0, {});
        // The cursor between two pictures
        ref<uint32_t>(0x584504) = 1;
        call(0x527950, {text("zutaten\\ZA01A_00.spr")});
        call(0x527a10, {1, 0, 0}); step();
        for (int i = 0; i < 5; ++i) { call(0x525cf0, {0, 0x200, 0, u(100 + i * 30) | u(200) << 16}); record(u(m.cursor->x)); record(u(m.cursor->y)); }
        step(); step();
        call(0x527a50, {});
        ref<uint32_t>(0x584504) = 0;
        // A picture of the screen
        const addr copy = guest::call(0x54e221, {0x11c});
        thiscall(0x537230, copy, {800, 600, 2});
        thiscall(0x539280, m.context.value, {guest::to_guest(pixels().data()), kWidth, kHeight, kWidth * 2});
        call(0x523de0, {copy});
        for (uint32_t i = 0; i < 100; ++i) record(ref<uint32_t>(ref<addr>(copy + 0x18) + i * 9600));
        thiscall(0x52f850, w, {1, 10, 10, font, text("still here")});
        // What is missing
        const uint32_t empty = call(0x523c90, {text("MISSING.tga"), recorder});
        call(0x523d60, {empty}); step(); call(0x526700, {call(0x528040, {empty, 0})}); step();
        const auto box_font = m.box.font;
        m.box.font = guest::ptr<char>(text("MISSING.fnt", 0x300));
        record(guest::call(0x5268c0, {menu, text("no font"), 1, text("Yes", 0x500)}));
        m.box.font = box_font;
        record_call(0x51e9d0, buffer + 0x700, {menu}); results(0x700, 10);
        const addr numbers = guest::call(0x54e221, {0x14});
        ref<std::array<uint32_t, 5>>(numbers) = {0x55c774, 0, 0, 0, 0};
        for (uint32_t i = 0; i < 45; ++i) record_call(0x522f40, numbers, {i * 3});
        record_call(0x522ed0, numbers, {1});
        call(0x526700, {w}); step();
        call(0x527250, {});
    }, 200);
}
