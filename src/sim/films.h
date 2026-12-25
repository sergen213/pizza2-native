#pragma once
#include "sim/sprite.h"

namespace pc2::sim {
struct Archives;
// The player for films. A film is a number that only the player understands.
class Films {
public:
    virtual uint32_t open(Archives&, const char* file) = 0; // 0: cannot be played
    virtual void close(uint32_t film) = 0;
    virtual Size size(uint32_t film) = 0;
    virtual bool frame_is_due(uint32_t film) = 0;
    virtual void rewind(uint32_t film) = 0;
protected:
    ~Films() = default;
};
void set_films(Films&);
Films& films();
} // namespace pc2::sim
