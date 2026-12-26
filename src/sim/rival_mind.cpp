#include "sim/rival_mind.h"
#include <atomic>

namespace pc2::sim {
namespace {
std::atomic<RivalMind*> g_mind;
} // namespace

void set_rival_mind(RivalMind* m) { g_mind = m; }
RivalMind* rival_mind() { return g_mind; }
} // namespace pc2::sim
