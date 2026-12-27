// The random numbers.
#include "port/internal.h"
#include "port/port.h"
#include "sim/host.h"

namespace pc2::port {
using namespace guest;
void install_random() {
    replace(0x4034d0, "random in range", {0x56, 0x57, 0xe8, 0x0b, 0xbc}, [](Call& c) { c.r.eax = sim::random().in_range(int32_t(c.args[0]), c.args[1]); }, 0);
}
} // namespace pc2::port
