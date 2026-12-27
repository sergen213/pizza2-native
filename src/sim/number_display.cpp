// The number with rolling digits that shows the money.
#include "sim/number_display.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <bit>
#include <mutex>
#include "sim/gui_canvas.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
NumberPorts* g_ports = nullptr;
constexpr float kDigitHeight = 16, kStrip = 160;                        // ten digits
constexpr int32_t kDigitWidth = 12;
constexpr uint32_t kStepMs = 50;
constexpr float kFast = 20, kBlurred = 4, kMoreBlurred = 8;

// Half a roll: how the speed changes over 15 steps, a Bezier curve through four values. The original keeps intermediate results as float.
void curve(const float (&p)[4], float* to) {
    constexpr float kBasis[4][4] = {{-1, 3, -3, 1}, {3, -6, 3, 0}, {-3, 3, 0, 0}, {1, 0, 0, 0}};
    float factors[4];
    for (int i = 0; i < 4; ++i) {
        double sum = 0;
        for (int k = 0; k < 4; ++k) sum += double(kBasis[i][k]) * p[k];
        factors[i] = float(sum);
    }
    for (int step = 0; step < NumberDisplay::kSteps / 2; ++step) {
        const double t = double(step) * (1 / 15.f), square = t * t;
        const float powers[4] = {float(square * t), float(square), float(t), 1};
        double sum = 0;
        for (int i = 0; i < 4; ++i) sum += double(powers[i]) * factors[i];
        to[step] = float(sum);
    }
}
// Pixels that a wheel turns. Every wheel turns once more than the one before it.
double way(const NumberDisplay::Digit& d, bool up, int32_t turns, bool changes_colour) {
    const double difference = double(d.target) - d.position;
    double w = 0;
    if (up) w = difference > 0 ? difference : difference < 0 ? kStrip + difference : 0;
    else w = difference < 0 ? difference : difference > 0 ? difference - kStrip : 0;
    if (changes_colour && turns < 2) turns += turns == 0 ? 2 : 1;       // the colour changes when a wheel is at its end
    return up ? w + turns * kStrip : w - turns * kStrip;
}
} // namespace
void set_number_ports(NumberPorts& p) { g_ports = &p; }
// Another thread than that of the pages sets the number when a guest pays. In the original it can still use the canvas of a page that has just been closed.
static std::recursive_mutex g_in_use;

void NumberDisplay::create(uint32_t new_menu, const char* picture, const char* negative_picture) {
    for (Digit& d : digits) { d.position = 0; d.step = d.negative = d.rolls = 0; }
    last_step = 0;
    menu = from_address<gui::MenuSystem>(new_menu);
    for (int n = 0; n < 2; ++n) for (int i = 0; i < 3; ++i) {
        char file[260];
        std::snprintf(file, sizeof file, "%s%d.spr", n ? negative_picture : picture, i + 1);
        menu->load_picture(file, true, pictures[n][i]);
    }
    amount = 0;
    canvas = nullptr;
    window = nullptr;
}
void NumberDisplay::destroy() {
    const std::lock_guard lock(g_in_use);
    if (canvas) canvas->stop_drawing();
    for (auto& set : pictures) for (const gui::PictureRef& p : set) menu->release_picture(p.name);
}
void NumberDisplay::open(uint32_t new_window, int32_t canvas_id) {
    const std::lock_guard lock(g_in_use);
    window = from_address<gui::Window>(new_window);
    canvas = window->canvas(canvas_id);
    draw(canvas.value);
}
void NumberDisplay::close() {
    const std::lock_guard lock(g_in_use);
    window = nullptr;
    canvas = nullptr;
}

void NumberDisplay::set(int64_t new_value, bool roll) {
    const std::lock_guard lock(g_in_use);
    value = new_value;
    negative = new_value < 0;
    const int64_t new_amount = negative ? -new_value : new_value;
    const bool up = new_amount > amount;
    amount = new_amount;
    char text[32];
    std::snprintf(text, sizeof text, "%0*d", kDigits, int32_t(new_amount)); // the original also shows only the lower half
    int32_t rolling = 0;
    for (int i = 0; i < kDigits; ++i) {
        Digit& d = digits[i];
        d.target = float(text[i] - '0') * kDigitHeight;
        if (!canvas || !roll) {
            d.position = d.target;
            d.negative = negative;
            d.rolls = d.step = 0;
            continue;
        }
        const bool changes_colour = d.negative != negative, stays = !rolling && d.target == d.position;
        if (stays) {
            d.rolls = 0;
            if (!changes_colour) continue;
        }
        const double distance = way(d, up, rolling, changes_colour);
        // It goes on from the speed that it has. Behind the last speed the original reads the next field.
        float now = 0, next = 0;
        if (d.rolls && d.step < kSteps) {
            now = d.speed[d.step];
            next = d.step + 1 < kSteps ? d.speed[d.step + 1] : std::bit_cast<float>(d.negative);
        }
        const float fast = distance > 0 ? kFast : -kFast;
        curve({now, next, fast, fast}, d.speed);
        curve({fast, fast, 0, 0}, d.speed + kSteps / 2);
        double sum = 0;
        for (const float v : d.speed) sum += v;
        const double factor = sum != 0 ? distance / sum : 1;
        for (float& v : d.speed) v = float(factor * v);
        d.step = 0;
        d.rolls = 1;
        last_step = 0;
        rolling += !stays;
    }
    if (canvas) canvas->set_draw_function(g_ports->draw_function(), address_of(this));
}

bool NumberDisplay::draw(uint32_t shown_canvas) {
    const std::lock_guard lock(g_in_use);
    const uint32_t now = gui::ports().milliseconds();
    int32_t steps = 0;
    if (!last_step) { last_step = now; steps = 1; }
    else for (; last_step < now; last_step += kStepMs) ++steps;
    gui::Canvas& to = *from_address<gui::Canvas>(shown_canvas);
    Surface& surface = reinterpret_cast<Surface&>(*to.context);
    to.clear();
    bool rolls = false;
    for (int i = 0; i < kDigits; ++i) {
        Digit& d = digits[i];
        int blur = 0;
        if (d.rolls) {
            rolls = true;
            for (int k = 0; k < steps && d.step < kSteps; ++k) d.position = float(double(d.position) + d.speed[d.step++]);
            const float speed = d.step ? std::fabs(d.speed[d.step - 1]) : 0;
            blur = speed > kMoreBlurred ? 2 : speed > kBlurred ? 1 : 0;
            for (; d.position > kStrip; d.negative = negative) d.position -= kStrip;
            for (; d.position < 0; d.negative = negative) d.position += kStrip;
            if (d.step == kSteps) { d.position = d.target; d.rolls = 0; }
        }
        pictures[d.negative != 0][blur].sprite->draw(surface, i * kDigitWidth, int32_t(0.5 - d.position));
    }
    return rolls;
}
} // namespace pc2::sim
