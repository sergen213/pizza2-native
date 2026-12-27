#pragma once
// The number with rolling digits that shows the money.
#include <cstddef>
#include <cstdint>
#include "sim/gui_element.h"

namespace pc2::sim {
namespace gui { struct Canvas; }
class NumberPorts {
public:
    virtual uint32_t draw_function() = 0;                               // address of NumberDisplay::draw(), for a canvas
protected:
    ~NumberPorts() = default;
};
void set_number_ports(NumberPorts&);

// Digits on wheels, like a mileage counter: they roll to a new number. Negative numbers have another colour.
struct NumberDisplay {
    static constexpr int kDigits = 9, kSteps = 30;                      // steps of one roll
    struct Digit {
        float position, target;                                         // in pixels from the top of the strip
        int32_t step;
        float speed[kSteps];                                            // pixels in this step
        int32_t negative, rolls;
    };

    Ptr<gui::MenuSystem> menu;
    Ptr<gui::Canvas> canvas;                                            // null: not shown
    // strips with all digits below each other: positive or negative; sharp, blurred, more blurred
    gui::PictureRef pictures[2][3];
    int64_t amount;                                                     // without sign
    Ptr<gui::Window> window;
    uint32_t last_step;                                                 // time, 0: the next picture begins now
    int64_t value;
    int32_t negative;
    Digit digits[kDigits];

    void create(uint32_t menu, const char* picture, const char* negative_picture);
    void destroy();
    void open(uint32_t window, int32_t canvas_id);
    void close();
    void set(int64_t value, bool roll);
    void roll(int64_t from, int64_t change) { set(from, false); set(from + change, true); }
    bool draw(uint32_t canvas);                                         // false: nothing rolls any more
};
static_assert(offsetof(NumberDisplay, amount) == 0x1a0 && offsetof(NumberDisplay, value) == 0x1b0);
static_assert(sizeof(NumberDisplay::Digit) == 0x8c && offsetof(NumberDisplay, digits) == 0x1bc);
} // namespace pc2::sim
