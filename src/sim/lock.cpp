// A lock that a thread can take several times.
#include "sim/lock.h"
#include <cstring>
#include "sim/host.h"

namespace pc2::sim {
void Lock::create(const char* new_name) {
    vtable = host().vtable(Class::Lock);
    host().create_section(section);
    std::strcpy(name, new_name);
    owner = 0;
    depth = 0;
}
void Lock::destroy() {
    vtable = host().vtable(Class::Lock);
    host().destroy_section(section);
}
void Lock::enter() { host().enter(section); owner = host().thread_id(); ++depth; }
void Lock::leave() { --depth; host().leave(section); }
} // namespace pc2::sim
