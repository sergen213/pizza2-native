#include "port/internal.h"
#include "port/port.h"
#include "sim/random.h"

namespace pc2::port {
using namespace guest;
namespace {
thread_local sim::Random t_random; // a guest thread is a host thread, so this has the lifetime of the original's state
void seed(Call& c) { t_random.seed(c.args[0]); }
void next(Call& c) { c.r.eax = uint32_t(t_random.next()); }
void in_range(Call& c) { c.r.eax = t_random.in_range(int32_t(c.args[0]), c.args[1]); }
} // namespace

void install_random() {
    replace(0x54f0d5, "srand", {0xe8, 0xbe, 0x32, 0x00, 0x00}, seed, 0);
    replace(0x54f0e2, "rand", {0xe8, 0xb1, 0x32, 0x00, 0x00}, next, 0);
    replace(0x4034d0, "random in range", {0x56, 0x57, 0xe8, 0x0b, 0xbc}, in_range, 0);
}
} // namespace pc2::port
