#pragma once
#include "sim/map_ports.h"

namespace pc2::port {
// The surroundings of maps. Tests derive from it to hold the time.
class MapPorts : public sim::MapPorts {
public:
    MapPorts();                                     // game memory has to be there already
    uint32_t game_ms() override;
    sim::Lock& animation_lock() override;
    sim::Lock& frames_lock() override;
    sim::Lock& map_lock() override;
    sim::Lock& view_lock() override;
    sim::ChangedArea& changed_area() override;
    bool has_changed_area() override;
    int32_t view_width() override;
    int32_t view_height() override;
    bool has_bottom_bar() override;
    int32_t* plane_origins() override;
    sim::List& furniture_types() override;
    sim::List& people() override;
    sim::SpriteLibrary& library() override;
    int32_t save_version() override;
    void read_map_file(const char* name, const std::function<void(sim::Reader&)>& use) override;
    void report_unknown_sprite(const char* name) override;
    void set_view_limits(sim::Map&) override;
    int32_t view_columns() override;
    int32_t view_rows() override;
    uint32_t stream_buffer() const { return stream_buffer_; }
    // For texts that the original's streams read. In the original they are on its stack.
    static constexpr uint32_t kScratchBytes = 512;
    uint32_t scratch() const { return scratch_; }
private:
    uint32_t scratch_, stream_buffer_;              // in game memory
};
MapPorts& map_ports();
} // namespace pc2::port
