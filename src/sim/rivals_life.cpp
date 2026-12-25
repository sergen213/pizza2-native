#include <cstring>
#include "sim/host.h"
#include "sim/rivals.h"
#include "sim/stream.h"

namespace pc2::sim {
namespace { RivalsLifePorts* g_ports = nullptr; }
void set_rivals_life_ports(RivalsLifePorts& p) { g_ports = &p; }

void Rivals::construct() {
    vtable() = host().vtable(Class::Rivals);
    pause_wanted() = 1;                         // until the game has begun
    stop_wanted() = is_paused() = is_thinking() = 0;
    thread() = uint32_t(-1);
    drawing() = g_ports->open_drawing();
    g_ports->create_section(section());
    for (int p = 0; p < kPlayers; ++p) rival(p).is_computer() = rival(p).exists() = 0;
    g_ports->start_thread(*this);
}
void Rivals::destruct() {
    constexpr int kAttempts = 400;
    constexpr uint32_t kPauseMs = 10;
    vtable() = host().vtable(Class::Rivals);
    pause_wanted() = 0;
    stop_wanted() = 1;
    for (int i = 0; i < kAttempts && !has_stopped(); ++i) {
        g_ports->sleep(kPauseMs);
        pause_wanted() = 0;                     // others may have asked for a pause
    }
    if (!has_stopped()) g_ports->thread_hangs(position());
    if (drawing()) g_ports->close_drawing(*drawing());
    g_ports->destroy_section(section());
}
void Rivals::load(Reader& r) {
    std::memset(&field<std::byte>(0x3c), 0, kPlayers * Rival::kBytes);
    const auto bytes = r.get<uint32_t>();       // of each one; older versions had less
    for (int p = 0; p < kPlayers; ++p) r.read(&rival(p), bytes);
}
void Rivals::save(Writer& w) {
    w.put(uint32_t(Rival::kBytes));
    for (int p = 0; p < kPlayers; ++p) w.write(&rival(p), Rival::kBytes);
}
} // namespace pc2::sim
