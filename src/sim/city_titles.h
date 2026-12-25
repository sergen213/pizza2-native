#pragma once
#include <cstdint>
#include "sim/texts.h"

namespace pc2::sim {
// What people without a full name are called; the numbers are those of phrases.
enum class CityText : int32_t {
    HealthOffice = 69, EmploymentOffice = 70, TaxOffice = 71, Punk = 94, Courier = 95, Gangster = 96, Thug = 97, FatMan = 486,
    Mayor = 1185, Cleaner = 1200, FlyerBoy = 1203, Exterminator = 1207, Celebrity = 1211
};
inline const char* text(CityText t) { return texts()[int32_t(t)]; }
} // namespace pc2::sim
