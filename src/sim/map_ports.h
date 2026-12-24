#pragma once
#include <cstdint>
#include "sim/changed_area.h"
#include "sim/lock.h"

namespace pc2::sim {
// What maps, their figures and animations need from original code and from the engine.
class MapPorts {
public:
    virtual uint32_t game_ms() = 0;                 // scaled by the game speed
    virtual Lock& animation_lock() = 0;             // all animations
    virtual Lock& frames_lock() = 0;                // loading of animation frames
    virtual Lock& map_lock() = 0;                   // cells and their animations
    virtual ChangedArea& changed_area() = 0;        // of the view
    virtual int32_t view_width() = 0;               // at normal size
    virtual int32_t view_height() = 0;
    virtual bool has_bottom_bar() = 0;              // the page that covers the lowest part of the view
    virtual int32_t* plane_origins() = 0;           // by company, see PlaneOrigin
    virtual void plane_has_left(int32_t company) = 0; // it starts again when the campaign goes on
    virtual void car_starts_again(uint32_t car) = 0; // at another place of the city
    // Reads a part of a file of an archive container. False when there is no such file.
    virtual bool read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) = 0;
protected:
    ~MapPorts() = default;
};
void set_map_ports(MapPorts&);
MapPorts& map_ports();

constexpr int32_t kCompanies = 6;
enum class PlaneOrigin : int32_t { None = -1, Above = 1, Below, Right, Left }; // where a plane with advertising came from
} // namespace pc2::sim
