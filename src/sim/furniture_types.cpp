#include "sim/furniture.h"
#include <algorithm>
#include <cstring>
#include "sim/company_ports.h"
#include "sim/host.h"
#include "sim/player.h"
#include "sim/rounding.h"

namespace pc2::sim {
double FurnitureType::price(Player* buyer) {
    constexpr double kPrices[] = {0, 20, 100, 500, 150, 300, 180};      // by kind
    const double base = kPrices[kind() >= 1 && kind() <= 6 ? kind() : 1];
    return rounded(float((100 - 3 * buyer->talent(Talent::Purchaser)) * base * oven_size() * 0.01));
}
int32_t FurnitureType::variants() {
    int32_t n = 0;
    while (n < kVariants && tiles(n)[0] != -1) ++n;
    return n;
}
int32_t FurnitureType::directions(int32_t variant) {
    const int16_t* const t = tiles(variant);
    return int32_t(std::find(t, t + kDirections, -1) - t);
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
        int32_t kind;
        std::memcpy(&kind, record, sizeof kind);
        if (kind == FurnitureType::kEnd) break;
        auto* const t = static_cast<FurnitureType*>(host().allocate(FurnitureType::kBytes));
        t->vtable() = host().vtable(Class::FurnitureType);
        std::memcpy(&t->field<std::byte>(FurnitureType::kRecord), record, kBytes);
        std::strcpy(t->name(), ports.furniture_name(n));                // the records have names in German
        for (int32_t v = 0; v < FurnitureType::kVariants; ++v)
            for (int32_t d = 0; d < FurnitureType::kDirections; ++d) if (const int16_t s = t->tiles(v)[d]; s != -1) by_sprite[s] = t;
        to.add(t);
    }
}
} // namespace pc2::sim
