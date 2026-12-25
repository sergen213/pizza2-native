#pragma once
#include <cstdint>
#include <functional>
#include "sim/changed_area.h"
#include "sim/game.h"
#include "sim/list.h"
#include "sim/lock.h"

namespace pc2::sim {
struct Cell;
struct Furniture;
struct Map;
struct Picture;
struct Restaurant;
struct Sprite;
struct SpriteLibrary;
class Reader;
// What maps, their figures and animations need from original code and from the engine.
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
    virtual void plane_has_left(int32_t company) = 0; // it starts again when the campaign goes on
    virtual void car_starts_again(uint32_t car) = 0; // at another place of the city
    // Reads a part of a file of an archive container. False when there is no such file.
    virtual bool read_file(uint32_t container, const char* name, uint32_t offset, void* to, uint32_t bytes) = 0;
    // Furniture and people
    virtual List& furniture_types() = 0;
    virtual List& people() = 0;
    virtual SpriteLibrary& library() = 0;
    virtual void show_condition(Furniture&) = 0;    // on the page of a piece, when it is open
    virtual void chair_breaks(Restaurant&, Furniture&) = 0; // a guest may sit on it
    // Loading
    virtual int32_t save_version() = 0;             // of the file that is being loaded
    virtual Sprite* load_sprite(SpriteLibrary&, const char* name) = 0; // new objects
    virtual Sprite* load_floor(SpriteLibrary&, const char* name) = 0; // null when the file is missing
    virtual Picture* load_city_picture(SpriteLibrary&) = 0;
    virtual void read_map_file(const char* name, const std::function<void(Reader&)>& use) = 0; // of the directory Isokarten
    virtual void unknown_sprite(const char* name) = 0; // tells the player
    virtual void destroy(Object&) = 0;              // with its memory
    virtual void create_section(void*) = 0;
    virtual void destroy_section(void*) = 0;
    virtual void set_view_limits(Map&) = 0;
    virtual void bake_ground(Map&) = 0;             // shadows into the picture of a city
    virtual int32_t view_columns() = 0;
    virtual int32_t view_rows() = 0;
protected:
    ~MapPorts() = default;
};
void set_map_ports(MapPorts&);
MapPorts& map_ports();

enum class PlaneOrigin : int32_t { None = -1, Above = 1, Below, Right, Left }; // where a plane with advertising came from
} // namespace pc2::sim
