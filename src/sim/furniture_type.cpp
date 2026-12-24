#include "sim/furniture_type.h"
#include <algorithm>
#include <cstring>
#include "sim/company_ports.h"
#include "sim/host.h"
#include "sim/player.h"
#include "sim/rounding.h"

namespace pc2::sim {
double FurnitureType::price(Player* buyer) {
    constexpr double kPrices[] = {0, 20, 100, 500, 150, 300, 180};      // by category
    const double base = kPrices[category() >= 1 && category() <= 6 ? category() : 1];
    return rounded(float((100 - 3 * buyer->talent(Talent::Purchaser)) * base * price_factor() * 0.01));
}
int32_t FurnitureType::directions() {
    int32_t n = 0;
    while (n < kDirections && sprites(n)[0] != -1) ++n;
    return n;
}
int32_t FurnitureType::sprites_of(int32_t direction) {
    const int16_t* const s = sprites(direction);
    return int32_t(std::find(s, s + kSpritesPerDirection, -1) - s);
}
int32_t FurnitureType::position_of_sprite(int32_t sprite, int32_t direction) {
    const int16_t* const s = sprites(direction);
    const auto position = std::find(s, s + kSpritesPerDirection, sprite) - s;
    return position == kSpritesPerDirection ? -1 : int32_t(position);
}

FurnitureType* furniture_type_of(int32_t sprite) {
    return sprite < 0 || sprite >= FurnitureType::kSprites ? nullptr : company_ports().furniture_by_sprite()[sprite].get();
}
void create_furniture_types(List& to) {
    CompanyPorts& ports = company_ports();
    Ptr<FurnitureType>* const by_sprite = ports.furniture_by_sprite();
    std::fill_n(by_sprite, FurnitureType::kSprites, Ptr<FurnitureType>());
    constexpr uint32_t kBytes = FurnitureType::kBytes - FurnitureType::kRecord;
    const std::byte* record = ports.furniture_records();
    for (int32_t n = 0;; ++n, record += kBytes) {
        int32_t category;
        std::memcpy(&category, record, sizeof category);
        if (category == FurnitureType::kEnd) break;
        auto* const t = static_cast<FurnitureType*>(host().allocate(FurnitureType::kBytes));
        t->vtable() = host().vtable(Class::FurnitureType);
        std::memcpy(&t->field<std::byte>(FurnitureType::kRecord), record, kBytes);
        std::strcpy(t->name(), ports.furniture_name(n));                // the records have names in German
        for (int32_t d = 0; d < FurnitureType::kDirections; ++d)
            for (int32_t i = 0; i < FurnitureType::kSpritesPerDirection; ++i) if (const int16_t s = t->sprites(d)[i]; s != -1) by_sprite[s] = t;
        to.add(t);
    }
}
} // namespace pc2::sim
