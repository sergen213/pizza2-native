// Builds a window from its table.
#include "sim/window.h"
#include <algorithm>
#include <charconv>
#include <string>
#include <string_view>

namespace pc2::sim {
using namespace windows;
namespace {
void add_frames(const Frames& f, WindowToolkit& toolkit) {
    std::string file = f.file;
    const size_t digits = size_t(std::ranges::count(file, '#')), at = file.find('#');
    for (int i = 0; i < f.count; ++i) {
        if (digits) {
            const std::string number = std::to_string(f.first + i * f.step.number);
            file.replace(at, digits, std::string(digits - std::min(digits, number.size()), '0') + number);
        }
        toolkit.add(Picture{f.id + i * f.step.id, f.x + i * f.step.x, f.y + i * f.step.y, file.c_str()});
    }
}
std::string with_town(std::string file, const char* town) {
    if (const size_t at = file.find('*'); at != file.npos) file.replace(at, 1, town);
    return file;
}
struct Adder {
    WindowToolkit& toolkit;
    const char* town;
    void operator()(const Picture& p) const { toolkit.add(Picture{p.id, p.x, p.y, with_town(p.file, town).c_str()}); }
    void operator()(const Frames& f) const { add_frames(f, toolkit); }
    template <class E> void operator()(const E& e) const {
        if constexpr (requires { toolkit.format(e); }) { if (toolkit.add(e)) toolkit.format(e); }
        else toolkit.add(e);
    }
};
} // namespace

bool build(Window w, WindowToolkit& toolkit, uint32_t& number, const char* town) {
    const Layout& layout = layout_of(w);
    const std::string background = with_town(layout.background, town);
    number = toolkit.open(w, {layout.x, layout.y, background.c_str(), layout.elements});
    if (!toolkit.select(number)) return false;
    for (const Element& e : layout.elements) std::visit(Adder{toolkit, town}, e);
    return true;
}
} // namespace pc2::sim
