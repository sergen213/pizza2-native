#include <algorithm>
#include "sim/boxes.h"
#include "sim/gui_menu.h"
#include "sim/picture.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
// For the eye green is the brightest, blue the darkest colour. Here blue counts more than red.
uint16_t grey(uint16_t pixel) {
    const int32_t red = pixel >> 8 & 0xf8, green = pixel >> 3 & 0xfc, blue = pixel << 3 & 0xf8;
    const auto level = uint8_t((red + 6 * green + 3 * blue) / 10);
    return to_16_bits(level, level, level);
}
} // namespace
Picture& grey_copy_of_screen(gui::MenuSystem& menu) {
    constexpr int32_t kWidth = 800, kHeight = 600, kTwoBytes = 2;
    Picture& copy = *new_picture(kWidth, kHeight, kTwoBytes);
    menu.take_screen(copy);
    auto* const pixels = reinterpret_cast<uint16_t*>(copy.data().get());
    std::transform(pixels, pixels + kWidth * kHeight, pixels, grey);
    return copy;
}
} // namespace pc2::sim
