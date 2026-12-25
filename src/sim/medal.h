#pragma once
#include "sim/object.h"
#include "sim/stream.h"

namespace pc2::sim {
enum class MedalKind : int32_t { Contest, BestRestaurant, BestRoom };
// A prize that the leader of a company has won.
struct Medal {
    static constexpr uint32_t kBytes = 0x0c;
    uint32_t vtable;
    MedalKind kind;
    uint16_t year;

    void create();                  // of this year; the kind is up to the caller
    void create(Reader&);
    void destroy();
    void load(Reader&);
    void save(Writer&);
};
static_assert(sizeof(Medal) == 12);
} // namespace pc2::sim
