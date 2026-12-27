#pragma once
// A lock that a thread can take several times.
#include <cstdint>

namespace pc2::sim {
struct Lock {
    uint32_t vtable;
    uint32_t section[6];
    char name[52];
    uint32_t owner;                     // the last thread that entered
    int32_t depth;
    void create(const char* new_name = "-- no name --");   // the name is for the authors
    void destroy();
    void enter();
    void leave();
};
static_assert(sizeof(Lock) == 0x58);

class Locked {
public:
    explicit Locked(Lock& l) : lock_(l) { lock_.enter(); }
    ~Locked() { lock_.leave(); }
    Locked(const Locked&) = delete;
private:
    Lock& lock_;
};
} // namespace pc2::sim
