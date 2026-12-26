#pragma once
#include "sim/gui_element.h"

namespace pc2::sim::gui {
struct Film {                                               // of the film library
    uint32_t film;                                          // begins with width, height
    uint32_t sound;                                         // 0: the films have their own (src/port/films.cpp)
    int32_t reserved_08;
    int32_t stopped, loops, paused, doubled;
};
static_assert(sizeof(Film) == 0x1c);

// Shows a sprite, an animation, an image or a film.
struct PictureElement : Element {
    enum class Shows : int32_t { Sprite, Animation, Image, Film };
    static constexpr int32_t kNotTurned = -1;
    static constexpr uint32_t kAnimationMs = 100;
    PictureRef picture;                                     // a sprite. For the others the first 4 bytes are the pointer
    int32_t animation;                                      // its number in the set
    int32_t turn;
    Ptr<char> file;                                         // of an animation or image; null: made by the game
    Shows shows;
    int32_t held;
    int32_t owns;                                           // what it shows
    int32_t animation_ended;
    uint32_t elapsed;
    Ptr<Film> film;

    void create_sprite(int32_t id, int32_t x, int32_t y, const PictureRef&, bool owns, Window&);
    void create_animation(int32_t id, int32_t x, int32_t y, AnimationSet&, const char* file, bool owns, Window&);
    void create_film(int32_t id, int32_t x, int32_t y, const char* file, bool doubled, Window&);
    void destroy();
    void draw(Surface&, int32_t dx, int32_t dy);
    uint32_t message(Message, int32_t value, uint32_t data);
    bool hit(int32_t dx, int32_t dy);
    void tick(uint32_t ms);

    AnimationSet* animations() { return reinterpret_cast<Ptr<AnimationSet>&>(picture).get(); }
    Picture* image() { return reinterpret_cast<Ptr<Picture>&>(picture).get(); }     // also the film's
private:
    void begin(int32_t id, int32_t x, int32_t y, Shows, bool owns, Window&);
    void set_file(const char*);
    void set_picture(const PictureRef&, bool owned);
    void fit_sprite();
};
static_assert(sizeof(PictureElement) == 0xbc);
} // namespace pc2::sim::gui
