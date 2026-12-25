#include "sim/preferences.h"
#include <algorithm>
#include <cstring>
#include "sim/host.h"
#include "sim/sound.h"

namespace pc2::sim {
namespace {
PreferencesPorts* g_ports;
constexpr char kOptions[] = "Options", kSound[] = "Sound";
} // namespace
void set_preferences_ports(PreferencesPorts& p) { g_ports = &p; }

void Preferences::read() {
    std::memset(this, 0, sizeof *this);
    const bool known = g_ports->read_value(kOptions, this, sizeof *this);
    g_ports->read_value(kSound, &g_ports->sound_options(), sizeof(SoundOptions));
    if (known) return;
    minutes_between_saves = 5;
    kept_saves = 4;
    sex = int32_t(random().in_range(0, 1));
    for (int32_t part = 0; part < 4; ++part) portrait[part] = int32_t(random().in_range(0, g_ports->portrait_pictures(part) - 1));
    population = 250;
    play_time = 11;
    std::ranges::fill(goals, -1);
    has_missions = has_start_headquarters = has_most_headquarters = 1;
    most_headquarters = 6;
    detail = 3;
    std::ranges::fill(start_cash, 100);
    takes_part[0] = takes_part[1] = 1;                  // one opponent
}
void Preferences::store() {
    version = kVersion;
    g_ports->store_value(kOptions, this, sizeof *this);
    g_ports->store_value(kSound, &g_ports->sound_options(), sizeof(SoundOptions));
}
} // namespace pc2::sim
