#include "compare.h"
#include "port/windows.h"

using namespace pc2;
using namespace pc2::live;
namespace {
class WindowCompare : public Compare {};
// Makes a picture element. It copies a sprite record of 0x44 bytes from its own stack into the element and fills only part of it.
constexpr InnerFunction kPicture{0x531850, 0x10, 6};
size_t pictures(const sim::Layout& l) {
    size_t n = 0;
    for (const sim::Element& e : l.elements) n += std::holds_alternative<sim::Frames>(e) ? size_t(std::get<sim::Frames>(e).count) : std::holds_alternative<sim::Picture>(e);
    return n;
}
} // namespace

// Every window is built by the original and from the native layout. Same memory means: same elements, in the same places, with the
// same pictures, fonts, texts and handlers.
TEST_F(WindowCompare, EveryWindowIsTheSame) {
    port::prepare_windows();
    on_guest([] {
        const guest::addr number = guest::alloc(4);
        size_t unset = 0;
        for (const port::WindowFunction& f : port::window_functions()) {
            const auto original = [&] { return guest::call(f.builder, {number}); };
            CompareOptions options;
            options.ignore = unset_fields(original, {kPicture});
            unset += options.ignore.size();
            const Comparison c = compare(original, [&] { return port::build_window(f.window, guest::ref<uint32_t>(number)); }, options);
            EXPECT_TRUE(c) << "window " << int(f.window) << std::hex << ", original " << f.builder << ": " << c;
            EXPECT_GT(c.original_result, 0x10000u) << "no window " << int(f.window);
            EXPECT_LE(options.ignore.size(), 100 + 40 * pictures(sim::layout_of(f.window))) << "too much is unset to prove anything, window " << int(f.window);
        }
        std::cout << unset << " fields ignored\n";
    });
}
