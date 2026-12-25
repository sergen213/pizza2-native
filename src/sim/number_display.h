#pragma once
#include <cstddef>
#include <cstdint>
#include "sim/object.h"

namespace pc2::sim {
struct NumberDisplay;
class NumberPorts {
public:
    virtual void load_picture(uint32_t menu, const char* file, void* picture) = 0;
    virtual void release_picture(uint32_t menu, void* picture) = 0;
    virtual uint32_t canvas(uint32_t window, int32_t id) = 0;
    virtual void draw_every(uint32_t canvas, uint32_t ms, NumberDisplay&) = 0;      // calls NumberDisplay::draw() until it returns false
    virtual void stop_drawing(uint32_t canvas) = 0;
    virtual uint32_t surface(uint32_t canvas) = 0;
    virtual void clear(uint32_t canvas) = 0;
    virtual void draw(uint32_t sprite, uint32_t surface, int32_t x, int32_t y) = 0;
    virtual uint32_t time_ms() = 0;
protected:
    ~NumberPorts() = default;
};
void set_number_ports(NumberPorts&);

// Digits on wheels, like a mileage counter: they roll to a new number. Negative numbers have another colour.
struct NumberDisplay {
    static constexpr int kDigits = 9, kSteps = 30;                      // steps of one roll
    struct Picture { std::byte unknown[0x40]; uint32_t sprite; };       // a strip with all digits below each other
    struct Digit {
        float position, target;                                         // in pixels from the top of the strip
        int32_t step;
        float speed[kSteps];                                            // pixels in this step
        int32_t negative, rolls;
    };

    uint32_t menu, canvas;                                              // canvas 0: not shown
    Picture pictures[2][3];                                             // positive or negative; sharp, blurred, more blurred
    int64_t amount;                                                     // without sign
    uint32_t window;
    uint32_t last_step;                                                 // time, 0: the next picture begins now
    int64_t value;
    int32_t negative;
    Digit digits[kDigits];

    void create(uint32_t menu, const char* picture, const char* negative_picture);
    void destroy();
    void open(uint32_t window, int32_t canvas_id);
    void close();
    void set(int64_t value, bool roll);
    bool draw(uint32_t canvas);                                         // false: nothing rolls any more
};
static_assert(offsetof(NumberDisplay, amount) == 0x1a0 && offsetof(NumberDisplay, value) == 0x1b0);
static_assert(sizeof(NumberDisplay::Digit) == 0x8c && offsetof(NumberDisplay, digits) == 0x1bc);
} // namespace pc2::sim
