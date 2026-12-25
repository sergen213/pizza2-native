#pragma once
#include <cstdint>
#include "sim/changed_area.h"

namespace pc2::sim {
// The screen belongs to the host. The game draws on one picture in memory and says when it can be seen; the picture stays where it is
// and as it is, so that the game can change parts of it afterwards.
class ScreenHost {
public:
    struct Picture { uint16_t* pixels; int32_t width, height, row_bytes; };
    enum class Pointer : int32_t { None, Arrow, Hourglass };

    virtual Picture picture() = 0;
    virtual void show() = 0;                                    // all of it
    virtual void show(const Rect& part) = 0;                    // only this part is new
    virtual void show_pointer(Pointer) = 0;                     // of the mouse; any thread
protected:
    ~ScreenHost() = default;
};
void set_screen_host(ScreenHost&);
ScreenHost& screen_host();
} // namespace pc2::sim
