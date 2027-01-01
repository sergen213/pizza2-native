// Making, deleting, saving and loading the computer players.
#include <cstring>
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/rival_ports.h"
#include "sim/rivals.h"
#include "sim/stream.h"
#include "sim/surface.h"

namespace pc2::sim {
void Rivals::construct() {
    vtable() = host().vtable(Class::Rivals);
    pause_wanted() = 1;                         // until the game has begun
    stop_wanted() = is_paused() = is_thinking() = 0;
    thread() = uint32_t(-1);
    drawing() = drawing_ports().display_surface().new_child();
    host().create_section(section());
    for (int p = 0; p < kPlayers; ++p) rival(p).is_computer() = rival(p).exists() = 0;
    rival_ports().start_thread(*this);
}
void Rivals::destruct() {
    constexpr int kAttempts = 400;
    constexpr uint32_t kPauseMs = 10;
    vtable() = host().vtable(Class::Rivals);
    stop_wanted() = 1;
    pause_wanted() = 0;
    for (int i = 0; i < kAttempts && !has_stopped(); ++i) {
        rival_ports().sleep(kPauseMs);
        pause_wanted() = 0;                     // others may have asked for a pause
    }
    if (!has_stopped()) rival_ports().thread_hangs(position());
    forget_minds();
    host().destroy(drawing().get());
    host().destroy_section(section());
}
void Rivals::load(Reader& r) {
    std::memset(static_cast<void*>(&rival(0)), 0, kPlayers * Rival::kBytes);
    const auto bytes = r.get<uint32_t>();       // of each one; older versions had less
    for (int p = 0; p < kPlayers; ++p) r.read(&rival(p), bytes);
}
void Rivals::save(Writer& w) {
    w.put(uint32_t(Rival::kBytes));
    for (int p = 0; p < kPlayers; ++p) w.write(&rival(p), Rival::kBytes);
}
} // namespace pc2::sim
