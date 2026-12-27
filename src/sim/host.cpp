// Memory and the tables of the classes: what every object needs from the outside.
#include "sim/host.h"

namespace pc2::sim {
namespace { Host* g_host = nullptr; }
void set_host(Host& h) { g_host = &h; }
Host& host() { return *g_host; }
} // namespace pc2::sim
