#include "sim/gui_picture.h"
#include "sim/animation.h"
#include "sim/films.h"
#include "sim/gui_menu.h"
#include "sim/gui_window.h"
#include "sim/host.h"
#include "sim/map_ports.h"

namespace pc2::sim {
namespace { Films* g_films; }
void set_films(Films& f) { g_films = &f; }
Films& films() { return *g_films; }

namespace gui {
void PictureElement::begin(int32_t new_id, int32_t new_x, int32_t new_y, Shows what, bool own, Window& w) {
    Element::create(new_id, new_x, new_y, w, Kind::Picture);
    owns = own;
    held = 0;
    file = {};
    animation_ended = 1;
    turn = kNotTurned;
    elapsed = 0;
    reinterpret_cast<uint32_t&>(picture) = 0;
    film = {};
    shows = what;
}
void PictureElement::set_file(const char* name) { if (*name) file = copy_text(name); }
void PictureElement::create_sprite(int32_t new_id, int32_t new_x, int32_t new_y, const PictureRef& what, bool own, Window& w) {
    begin(new_id, new_x, new_y, Shows::Sprite, own, w);
    picture = what;
    fit_sprite();
}
void PictureElement::fit_sprite() {
    const Point p = picture.sprite->position();
    const Size s = picture.sprite->picture();
    area.left = x + p.x;
    area.top = y + p.y;
    set_size(s.width, s.height);
}
void PictureElement::create_animation(int32_t new_id, int32_t new_x, int32_t new_y, AnimationSet& set, const char* name, bool own, Window& w) {
    begin(new_id, new_x, new_y, Shows::Animation, own, w);
    set_file(name);
    reinterpret_cast<Ptr<AnimationSet>&>(picture) = &set;
    animation = set.add(-1);
    const AnimationSet::Bounds b = set.bounds();
    const Sequence& first = set.sequences()[0];
    area.left += b.left + whole(first.offset_x);
    area.top += b.top + whole(first.offset_y);
    set_size(b.width, b.height);
    menu().ticking.add(this);
}
void PictureElement::create_film(int32_t new_id, int32_t new_x, int32_t new_y, const char* name, bool doubled, Window& w) {
    begin(new_id, new_x, new_y, Shows::Film, true, w);
    film = static_cast<Film*>(host().allocate(sizeof(Film)));
    *film = {};
    film->sound = films().prepare_sound();
    film->doubled = doubled;
    film->stopped = 1;
    film->film = films().open(*menu().archives, name);
    if (!film->film) {
        shows = Shows::Image;                               // without an image: nothing
        set_size(0, 0);
        return;
    }
    Size s = films().size(film->film);
    if (doubled) s = {s.width * 2, s.height * 2};
    reinterpret_cast<Ptr<Image>&>(picture) = drawing().new_image(s.width, s.height);
    ports().show_frame(*this);
    set_size(s.width, s.height);
    menu().ticking.add(this);
}
void PictureElement::destroy() {
    if (shows == Shows::Animation || shows == Shows::Film) menu().ticking.remove(address_of(this));
    if (owns) switch (shows) {
        case Shows::Sprite:
            if (picture.name[0]) menu().release_picture(picture.name);
            else drawing().destroy(picture.sprite.get());
            break;
        case Shows::Animation:
            animations()->remove(animation);
            drawing().destroy(animations());
            break;
        case Shows::Image: drawing().destroy(image()); break;
        case Shows::Film:                                   // the original forgets the image
            if (film->film) films().close(film->film);
            film->film = 0;
            break;
    }
    if (file) host().release(file.get());
    if (film) {
        if (film->sound) films().release_sound(film->sound);
        host().release(film.get());
    }
    destroy_base();
}
void PictureElement::draw(Context& to, int32_t dx, int32_t dy) {
    switch (shows) {
    case Shows::Sprite:
        if (!picture.sprite) break;
        if (turn != kNotTurned) drawing().turn(*picture.sprite, uint32_t(turn));
        drawing().draw_element(*picture.sprite, to, x + dx, y + dy);
        break;
    case Shows::Animation: if (animations()) drawing().draw(*animations(), to, animation, x + dx, y + dy); break;
    case Shows::Image: case Shows::Film: if (image()) drawing().draw(*image(), to, x + dx, y + dy); break;
    }
}
void PictureElement::set_picture(const PictureRef& new_picture, bool owned) {
    if (owns) menu().release_picture(picture.name);
    picture = new_picture;
    redraw();
    fit_sprite();
    redraw();
    owns = owned;
}
uint32_t PictureElement::message(Message m, int32_t value, uint32_t data) {
    const bool is_film = shows == Shows::Film, is_animation = shows == Shows::Animation, is_sprite = shows == Shows::Sprite;
    switch (m) {
    case Message::IsPressed:                                // is it still running? For films 1: it pauses, 2: it has ended
        return is_film ? film->paused ? 1 : film->stopped ? 2 : 0 : is_animation ? !animation_ended : 0;
    case Message::MouseMove: hovered = 1; return uint32_t(held);
    case Message::MouseLeave: hovered = 0; return uint32_t(held);
    case Message::LeftPress: return uint32_t(held = 1);
    case Message::LeftRelease: notify(Note::Static); [[fallthrough]];
    case Message::Cancel: held = 0; return 0;
    case Message::RightRelease:
        if (hovered) notify(Note::StaticRightClick);
        return uint32_t(held);
    case Message::GetContent:
        if (is_animation) *pointer<int32_t>(data) = animation;
        return is_sprite ? picture.sprite.value : is_film ? 0 : address_of(image());
    case Message::SetPicture:
        if (!is_sprite) return 0;
        set_picture(*pointer<PictureRef>(data), value);
        return 1;
    case Message::GetPicture: return is_sprite ? address_of(&picture) : 0;
    case Message::SetTurn: turn = value & 7; return 0;
    case Message::GetTurn: return uint32_t(turn);
    case Message::FilmSummary: return is_film ? films().summary(film->film) : 0;
    case Message::StartFilm:
        if (is_film) {
            films().rewind(film->film);
            film->loops = value;
            film->stopped = film->paused = 0;
        }
        return 0;
    case Message::StopFilm: if (is_film) film->stopped = 1; return 0;
    case Message::PauseFilm: if (is_film) film->paused = 1; return 0;
    case Message::ContinueFilm: if (is_film) film->paused = 0; return 0;
    case Message::StartAnimation:
        if (is_animation) {
            animations()->start(animation, value);
            animation_ended = 0;
        }
        return 0;
    case Message::StopAnimation: if (is_animation) animations()->stop(animation); return 0;
    default: return 0;
    }
}
bool PictureElement::hit(int32_t dx, int32_t dy) { return shows != Shows::Sprite || drawing().hit(*picture.sprite, dx, dy); }
void PictureElement::tick(uint32_t ms) {
    if (shows == Shows::Film) {
        if (film->stopped || !films().frame_is_due(film->film)) return;
        ports().show_frame(*this);
        redraw();
        return;
    }
    elapsed += ms;
    if (elapsed <= kAnimationMs) return;
    do elapsed -= kAnimationMs; while (elapsed > kAnimationMs);
    AnimationSet& set = *animations();
    if (animation >= 0 && animation < set.capacity() && set.animations()[animation].running) {
        set.advance(animation, map_ports().game_ms());
        redraw();
    } else if (!animation_ended) {
        animation_ended = 1;
        notify(Note::AnimationStopped);
    }
}
} // namespace gui
} // namespace pc2::sim
