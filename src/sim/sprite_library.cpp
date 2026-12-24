#include "sim/sprite_library.h"
#include <algorithm>
#include <cstring>
#include "sim/stream.h"

namespace pc2::sim {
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
