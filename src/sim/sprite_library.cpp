// All sprites and animations of the maps, which are loaded when they are needed.
#include "sim/sprite_library.h"
#include <algorithm>
#include <cstddef>
#include <cstring>
#include <string>
#include <string_view>
#include "sim/archive_file.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/map.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"
#include "sim/program.h"
#include "sim/stream.h"

namespace pc2::sim {
// ---- life ------------------------------------------------------------------------------------------------------
void SpriteLibrary::load() {
    constexpr int32_t kStep = 16;                   // of the progress that is shown
    Archives& archives = *from_address<Archives>(container());
    ArchiveFile index(archives, "isodaten.idx");
    index.read(&sprite_count(), sizeof(int32_t));
    begin_loading_progress(sprite_count());
    const auto load_sprite = [&](const char* file) {
        auto* const s = static_cast<Sprite*>(host().allocate(Sprite::kBytes));
        s->vtable() = host().vtable(Class::Sprite);
        s->create(drawing_ports().display_surface(), archives, file, true, false);
        return s;
    };
    for (int32_t i = 0; i < sprite_count(); ++i) {
        if (i % kStep == 0) show_loading_progress(i);
        LibrarySprite& entry = sprites()[i];
        index.read(&entry.layer, sizeof entry.layer);
        index.read(entry.name, sizeof entry.name);
        entry.sprite = load_sprite(entry.name);
        struct Part { Ptr<Sprite>& sprite; const char* ending; };
        for (const Part& part : {Part{entry.lights, ".L.SPR"}, Part{entry.shadow, ".S.SPR"}, Part{entry.glow, ".M.SPR"}}) {
            part.sprite = nullptr;
            if (index.get<int32_t>() != 1) continue;
            const std::string_view name = entry.name;
            part.sprite = load_sprite((std::string(name.substr(0, name.find('.'))) + part.ending).c_str());
        }
        const auto animations = index.get<int32_t>();
        entry.animations = animations > 0 ? new_list(uint32_t(animations)) : nullptr;
        for (int32_t k = 0; k < animations; ++k) {
            auto* const a = static_cast<SpriteAnimation*>(host().allocate(sizeof(SpriteAnimation)));
            index.read(a, offsetof(SpriteAnimation, padding_45));
            a->set = new_animations(drawing_ports().display_surface(), archives, a->file);
            entry.animations->add(a);
        }
    }
}
void SpriteLibrary::destroy() {
    const auto drop = [](Object* o) { host().destroy(o); };
    if (palettes()) {
        palettes()->destroy();
        host().release(palettes().get());
    }
    for (int32_t i = 0; i < kRoom; ++i) {
        LibrarySprite& entry = sprites()[i];
        drop(entry.sprite.get());
        entry.sprite = nullptr;
        if (List* const animations = entry.animations.get()) {
            for (int32_t k = 0; k < animations->live; ++k) drop(animations->at<SpriteAnimation>(k)->set.get()); // the entries stay behind
            delete_list(animations);
        }
        for (Sprite* const s : {entry.lights.get(), entry.shadow.get(), entry.glow.get()}) drop(s);
    }
    for (Sprite* const s : {city_nothing().get(), city_taken().get(), room_nothing().get(), room_taken().get()}) drop(s);

    dirt()->remove(dirt_animation());
    signs()->remove(building_signs());
    for (int32_t company = 0; company < kCompanyCount; ++company) {
        planes()->remove(company_planes()[company]);
        for (int32_t side = 0; side < kSides; ++side) {
            plane_shield(side)->remove(plane_shield_animation(company, side));
            plane_label(side)->remove(plane_label_animation(company, side));
        }
    }
    constexpr int32_t kTwice = 16, kKinds = 2; // the look kTwice is the set of another one
    for (int32_t look = 0; look < kLooks; ++look) {
        if (look == kTwice) continue;
        for (int32_t kind = 0; kind < kKinds; ++kind) drop(people(kind, look).get());
        for (int32_t kind = 0; kind < kKinds; ++kind) drop(special_people(kind, look).get());
    }
    for (int32_t model = 0; model < kCarModels; ++model) drop(car(model).get());
    for (const int32_t model : {0, 1, 7, 13, 19, 25, 26, 32, 38, 39}) drop(car_lights(model).get()); // models of one shape share their lights
    for (const int32_t i : {0, 1, 2, 3, 5, 4, 6, 7, 8}) drop(sets()[i].get());
    for (int32_t side = 0; side < kSides; ++side) {
        drop(plane_shield(side).get());
        drop(plane_label(side).get());
    }
    for (int32_t i = 0; i < DrawingPorts::kRangeColours; ++i) for (const bool outer : {false, true}) drop(drawing_ports().range_dots(outer)[i].get());
    drop(drawing_ports().person_shadow().get());
    maps().destroy();
}

// ---- sprites ---------------------------------------------------------------------------------------------------
Sprite* SpriteLibrary::sprite(int32_t index) {
    if (index == -1) return nothing().get();
    if (index < 0) return taken().get();
    return index < kRoom ? sprites()[index].sprite.get() : nullptr;
}
int32_t SpriteLibrary::present_index(int32_t saved) {
    if (saved >= 0) return renumbered()[saved];
    return saved == -2 ? -2 : -1;
}
int32_t SpriteLibrary::find_exact(const char* name) {
    for (int32_t i = 0; i < kRoom; ++i) if (!std::strcmp(name, sprites()[i].name)) return i;
    return -1;
}
int32_t SpriteLibrary::find(char* name) {
    const auto to_upper = [](char* s) {
        for (; *s; ++s) if (*s >= 'a' && *s <= 'z') *s = char(*s - 'a' + 'A');
    };
    to_upper(name);
    for (int32_t i = 0; i < sprite_count(); ++i) {
        to_upper(sprites()[i].name);
        if (!std::strcmp(name, sprites()[i].name)) return i;
    }
    return -1;
}
void SpriteLibrary::read_renumbering(Reader& r) {
    for (int32_t i = 0; i < kRoom; ++i) {
        char name[sizeof(LibrarySprite::name)];
        r.read(name, sizeof name);
        if (const int32_t now = find_exact(name); now != -1) renumbered()[i] = uint16_t(now);
    }
}
void SpriteLibrary::write_names(Writer& w) {
    // Behind the end of a name the original writes what is left of longer names before it.
    char name[sizeof(LibrarySprite::name) + 2]{};
    for (int32_t i = 0; i < kRoom; ++i) {
        std::strcpy(name, sprites()[i].name);
        w.write(name, sizeof(LibrarySprite::name));
    }
}
void SpriteLibrary::restart_clocks() { for (int32_t i = 0; i < maps().live; ++i) maps().at<Map>(i)->restart_clocks(); }
void SpriteLibrary::drop_frames() {
    constexpr int32_t kFirst = 8, kSets = 41;
    const auto drop = [](Ptr<AnimationSet>& s) { if (s) s->drop_frames(); };
    for (int32_t i = 0; i < kSets; ++i) {
        drop(special_people(0, kFirst + i));
        drop(special_people(1, kFirst + i));
    }
    Ptr<AnimationSet>* const others = &special_people(2, 2); // the last one is planes()
    for (const int32_t i : {1, 0, 2, 3, 4, 5, 6}) drop(others[i]);
}
int32_t SpriteLibrary::animation_count(int32_t sprite) {
    return sprite >= 0 && sprites()[sprite].animations ? sprites()[sprite].animations->live : 0;
}
SpriteAnimation* SpriteLibrary::animation(int32_t sprite, int32_t index) {
    return index < animation_count(sprite) ? sprites()[sprite].animations->at<SpriteAnimation>(index) : nullptr;
}
} // namespace pc2::sim
