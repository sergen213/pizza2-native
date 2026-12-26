#pragma once
#include "sim/animation.h"
#include "sim/list.h"
#include "sim/sprite.h"

namespace pc2::sim {
class Reader;
class Writer;
// An animation that belongs to a sprite of the maps.
struct SpriteAnimation {
    uint8_t runs_always;                            // both 1: it starts with the map
    uint8_t runs_from_start;                        // kSometimes: it starts by chance
    static constexpr uint8_t kSometimes = 2;
    enum Place : uint8_t { OnTop = 1, Instead = 2 } place; // of the sprite
    uint8_t detail;                                 // it only runs when the player wants at least this much
    char name[15];
    char file[50];
    uint8_t reserved_45[3];
    Ptr<AnimationSet> set;
};
static_assert(sizeof(SpriteAnimation) == 0x4c);
struct LibrarySprite {
    uint8_t layer;                                  // in which it is put; 0 = ground marks, which are not drawn
    char name[50];
    uint8_t reserved_33;
    Ptr<Sprite> sprite, lights, shadow, glow;
    Ptr<List> animations;                           // of SpriteAnimation, or null
};
static_assert(sizeof(LibrarySprite) == 0x48);

// All sprites of the maps, and the maps that use them.
struct Surface;
struct SpriteLibrary : Object {
    static constexpr int32_t kRoom = 2500;
    void create(Archives&);                         // with the pictures of people, cars and signs (sprite_library_start.cpp)
    void load();                                    // from the index file: names now, pixels when they are first drawn
    void destroy();

    Ptr<Sprite>& nothing() { return field<Ptr<Sprite>>(0x04); }     // drawn for kNoSprite
    Ptr<Sprite>& taken() { return field<Ptr<Sprite>>(0x08); }       // drawn for other negative numbers
    Ptr<Sprite>& city_nothing() { return field<Ptr<Sprite>>(0x0c); }
    Ptr<Sprite>& room_nothing() { return field<Ptr<Sprite>>(0x10); }
    Ptr<Sprite>& city_taken() { return field<Ptr<Sprite>>(0x14); }
    Ptr<Sprite>& room_taken() { return field<Ptr<Sprite>>(0x18); }
    Ptr<PaletteSet>& palettes() { return field<Ptr<PaletteSet>>(0x1c); } // no file shares any
    int32_t& sprite_count() { return field<int32_t>(0x20); }
    LibrarySprite* sprites() { return &field<LibrarySprite>(0x24); }
    uint32_t& container() { return field<uint32_t>(0x2bf44); }      // the archives with the files
    uint8_t& detail() { return field<uint8_t>(0x2bf48); }           // the player's setting
    Ptr<AnimationSet>& people(int32_t kind, int32_t look) { return (&field<Ptr<AnimationSet>>(0x2bf4c))[kind * kLooks + look]; }
    Ptr<AnimationSet>& special_people(int32_t kind, int32_t look) { return (&field<Ptr<AnimationSet>>(0x2c234))[kind * kLooks + look]; }
    static constexpr int32_t kCars = 2, kCarModels = 45;            // as a kind of people(): the cars and then their lights
    Ptr<AnimationSet>& car(int32_t model) { return people(kCars, model); }
    Ptr<AnimationSet>& car_lights(int32_t model) { return people(kCars, kCarModels + model); }
    Ptr<AnimationSet>& angel() { return field<Ptr<AnimationSet>>(0x2c3bc); }
    Ptr<AnimationSet>& devil() { return field<Ptr<AnimationSet>>(0x2c3c0); }
    Ptr<AnimationSet>& stink_bomb() { return field<Ptr<AnimationSet>>(0x2c3c4); }
    Ptr<AnimationSet>& graffiti() { return field<Ptr<AnimationSet>>(0x2c3c8); }
    Ptr<AnimationSet>& explosion() { return field<Ptr<AnimationSet>>(0x2c3cc); }
    Ptr<AnimationSet>& bomb() { return field<Ptr<AnimationSet>>(0x2c3d0); }
    Ptr<AnimationSet>& signs() { return field<Ptr<AnimationSet>>(0x2c3b4); }        // above heads and buildings, a frame for each
    int32_t& building_signs() { return field<int32_t>(0x2c418); }                   // the animation in signs() for all buildings
    Ptr<AnimationSet>& dirt() { return field<Ptr<AnimationSet>>(0x2c3b8); }
    int32_t& dirt_animation() { return field<int32_t>(0x2c414); }
    // The two parts of the advertising on a plane, by the side it is seen from; and their animations, by company and side.
    Ptr<AnimationSet>& plane_label(int32_t side) { return (&field<Ptr<AnimationSet>>(0x2c3d8))[side]; }
    Ptr<AnimationSet>& plane_shield(int32_t side) { return (&field<Ptr<AnimationSet>>(0x2c3e8))[side]; }
    int32_t& plane_label_animation(int32_t company, int32_t side) { return (&field<int32_t>(0x2c434))[4 * company + side]; }
    int32_t& plane_shield_animation(int32_t company, int32_t side) { return (&field<int32_t>(0x2c494))[4 * company + side]; }
    Ptr<AnimationSet>& planes() { return field<Ptr<AnimationSet>>(0x2c3d4); }
    Ptr<AnimationSet>* sets() { return &field<Ptr<AnimationSet>>(0x2c3b4); } // nine: the ones above, from signs() to planes()
    static constexpr int32_t kSides = 4, kCompanyCount = 6;
    AnimationSet* figure_set(int32_t group, int32_t kind, int32_t look) {
        return group == 0 ? people(kind, look).get() : group == 1 ? special_people(kind, look).get() : nullptr;
    }
    int32_t* company_planes() { return &field<int32_t>(0x2c41c); }  // animations in planes()
    List& maps() { return field<List>(0x2c3f8); }
    static constexpr int32_t kCircleRadius = 2048;
    int32_t* circle_widths() { return &field<int32_t>(0x2c4f4); }   // of a circle, at every distance from its middle; for round pizzas
    // The view of a map: colours and lights in one buffer, which compose() writes to the target.
    Ptr<Surface>& view() { return field<Ptr<Surface>>(0x2f87c); }
    Ptr<Surface>& target() { return field<Ptr<Surface>>(0x2f880); }
    Ptr<Sprite>& view_buffer() { return field<Ptr<Sprite>>(0x2f884); }
    int32_t& target_x() { return field<int32_t>(0x2f888); }
    int32_t& target_y() { return field<int32_t>(0x2f88c); }
    void create_view(Surface& parent, int32_t width, int32_t height, Surface* target, int32_t x, int32_t y); // null: the same as before
    void compose();
    uint16_t* renumbered() { return &field<uint16_t>(0x2e4f4); }    // [kRoom]: index in a saved game -> index now

    static constexpr int32_t kLooks = 48;
    Sprite* sprite(int32_t index);
    int32_t present_index(int32_t saved);           // -1 and -2 stay, other negative numbers become -1
    int32_t find_exact(const char* name);           // -1 = none
    int32_t find(char* name);                       // upper or lower case; changes name, and names in the library, to upper case
    void read_renumbering(Reader&);                 // of a saved game
    void write_names(Writer&);
    void restart_clocks();                          // of the figures on all maps: the time of a pause does not count
    void drop_frames();                             // of people and planes
    int32_t animation_count(int32_t sprite);
    SpriteAnimation* animation(int32_t sprite, int32_t index);
};
} // namespace pc2::sim
