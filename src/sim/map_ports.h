#pragma once
// What the maps need from the outside.
#include <cstdint>
#include <functional>
#include "sim/changed_area.h"
#include "sim/game.h"
#include "sim/list.h"
#include "sim/lock.h"

namespace pc2::sim {
struct Map;
struct SpriteLibrary;
class Reader;
// What maps, their figures and animations need from the engine.
class MapPorts {
public:
    virtual uint32_t game_ms() = 0;                 // scaled by the game speed
    virtual Lock& animation_lock() = 0;             // all animations
    virtual Lock& frames_lock() = 0;                // loading of animation frames
    virtual Lock& map_lock() = 0;                   // cells and their animations
    virtual Lock& view_lock() = 0;                  // everything that is drawn
    virtual ChangedArea& changed_area() = 0;        // of the view
    virtual bool has_changed_area() = 0;            // false while a new game is being made
    virtual int32_t view_width() = 0;               // at normal size
    virtual int32_t view_height() = 0;
    virtual bool has_bottom_bar() = 0;              // the page that covers the lowest part of the view
    virtual int32_t* plane_origins() = 0;           // by company, see PlaneOrigin
    // Furniture and people
    virtual List& furniture_types() = 0;
    virtual List& people() = 0;
    virtual SpriteLibrary& library() = 0;
    // Loading
    virtual int32_t save_version() = 0;             // of the file that is being loaded
    virtual void read_map_file(const char* name, const std::function<void(Reader&)>& use) = 0; // of the directory Isokarten
    virtual void report_unknown_sprite(const char* name) = 0; // tells the player
    virtual void set_view_limits(Map&) = 0;         // Map::find_view_limits(), which the wide screen replaces
    virtual int32_t view_columns() = 0;
    virtual int32_t view_rows() = 0;
protected:
    ~MapPorts() = default;
};
void set_map_ports(MapPorts&);
MapPorts& map_ports();

enum class PlaneOrigin : int32_t { None = -1, Above = 1, Below, Right, Left }; // where a plane with advertising came from
} // namespace pc2::sim
