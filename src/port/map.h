#pragma once
#include "sim/map_ports.h"

namespace pc2::port {
// The surroundings of maps while original code still runs. Tests derive from it to hold the time.
class MapPorts : public sim::MapPorts {
public:
    uint32_t game_ms() override;
    sim::Lock& animation_lock() override;
    sim::Lock& frames_lock() override;
    sim::Lock& map_lock() override;
    sim::ChangedArea& changed_area() override;
    int32_t view_width() override;
    int32_t view_height() override;
    bool has_bottom_bar() override;
    int32_t* plane_origins() override;
    void plane_has_left(int32_t company) override;
    void car_starts_again(uint32_t car) override;
    bool read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) override;
};
} // namespace pc2::port
