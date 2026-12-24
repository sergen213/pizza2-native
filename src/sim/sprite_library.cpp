#include "sim/sprite_library.h"
#include <cstring>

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
int32_t SpriteLibrary::animation_count(int32_t sprite) {
    return sprite >= 0 && sprites()[sprite].animations ? sprites()[sprite].animations->live : 0;
}
SpriteAnimation* SpriteLibrary::animation(int32_t sprite, int32_t index) {
    return index < animation_count(sprite) ? sprites()[sprite].animations->at<SpriteAnimation>(index) : nullptr;
}
} // namespace pc2::sim
