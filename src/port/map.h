#pragma once
#include "sim/map_ports.h"

namespace pc2::port {
// The surroundings of maps while original code still runs. Tests derive from it to hold the time.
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
    void plane_has_left(int32_t company) override;
    void car_starts_again(uint32_t car) override;
    sim::List& furniture_types() override;
    sim::List& people() override;
    sim::SpriteLibrary& library() override;
    void show_condition(sim::Furniture&) override;
    void chair_breaks(sim::Restaurant&, sim::Furniture&) override;
    int32_t save_version() override;
    sim::Sprite* load_sprite(sim::SpriteLibrary&, const char* name) override;
    sim::Sprite* load_floor(sim::SpriteLibrary&, const char* name) override;
    sim::Picture* load_city_picture(sim::SpriteLibrary&) override;
    void read_map_file(const char* name, const std::function<void(sim::Reader&)>& use) override;
    void unknown_sprite(const char* name) override;
    void destroy(sim::Object&) override;
    void create_section(void*) override;
    void destroy_section(void*) override;
    void set_view_limits(sim::Map&) override;
    void bake_ground(sim::Map&) override;
    int32_t view_columns() override;
    int32_t view_rows() override;
    bool read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) override;
    uint32_t stream_buffer() const { return stream_buffer_; }
    // For what original functions read or return through a pointer. In the original these things are on its stack.
    static constexpr uint32_t kScratchBytes = 512;
    uint32_t scratch() const { return scratch_; }
private:
    uint32_t scratch_, stream_buffer_;              // in game memory
};
MapPorts& map_ports();
} // namespace pc2::port
