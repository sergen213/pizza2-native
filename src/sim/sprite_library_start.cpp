// The files that the sprite library needs from the start: people, cars and signs. Pixels are loaded when they are first drawn.
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numeric>
#include <string>
#include "sim/archives.h"
#include "sim/drawing_ports.h"
#include "sim/host.h"
#include "sim/sprite_library.h"
#include "sim/surface.h"

namespace pc2::sim {
namespace {
// By sex, 0 for men, and look, which is the number of a Role. Where no file is named, there is no picture.
struct PersonFile { int32_t sex, look; const char* name; };
constexpr PersonFile kInTheStreet[] = {
    {0, 0, "KID_M_SMA.ani"}, {0, 1, "TEEN_M_SMA.ani"}, {0, 2, "STUDENT_M_SMA.ani"}, {0, 3, "PROLL_M_SMA.ani"}, {0, 4, "BUERO_M_SMA.ani"},
    {0, 5, "BONZE_M_SMA.ani"}, {0, 6, "GRUFTIE_M_SMA.ani"}, {0, 7, "TOURISTEN_M_SMA.ani"}, {0, 19, "SERVICE_M_SMA.ani"}, {0, 17, "KOCH_M_SMA.ani"},
    {0, 24, "BUERGERMEISTER_M_SMA.ani"}, {0, 20, "LAUFBURSCHE_M_SMA.ani"}, {0, 22, "PUNK_M_SMA.ani"}, {0, 18, "MANAGER_M_SMA.ani"},
    {0, 31, "KURRIER_M_SMA.ani"}, {0, 30, "SCHLAEGER_M_SMA.ani"}, {0, 29, "DARKMAN_SMA.ani"}, {0, 13, "POLIZIST_SMA.ani"},
    {0, 10, "BEAMTER_M_SMA.ani"}, {0, 11, "FATMAN_M_SMA.ani"}, {0, 32, "KAMMERJAEGER_M_SMA.ani"}, {0, 14, "REINIGUNG_M_SMA.ani"},
    {0, 23, "WACHE_M_SMA.ani"}, {0, 15, "PROMMI_M_SMA.ani"}, {0, 33, "WISSENSCHAFTLER_M_SMA.ani"}, {0, 37, "ARBEITSLOS_KOCH_M_SMA.ani"},
    {0, 39, "ARBEITSLOS_SERVICE_M_SMA.ani"}, {0, 38, "ARBEITSLOS_MANAGER_M_SMA.ani"}, {0, 40, "ARBEITSLOS_LAUFBURSCHE_M_SMA.ani"},
    {0, 12, "LIEFERANT_M_SMA.ani"}, {0, 34, "WERBEJUNGE_M_SMA.ani"}, {1, 0, "KID_W_SMA.ani"}, {1, 1, "TEEN_W_SMA.ani"}, {1, 2, "STUDENT_W_SMA.ani"},
    {1, 3, "PROLL_W_SMA.ani"}, {1, 4, "BUERO_W_SMA.ani"}, {1, 5, "BONZE_W_SMA.ani"}, {1, 6, "GRUFTIE_W_SMA.ani"}, {1, 7, "TOURISTEN_W_SMA.ani"},
    {1, 19, "SERVICE_W_SMA.ani"}, {1, 17, "KOCH_W_SMA.ani"}, {1, 18, "MANAGER_W_SMA.ani"}, {1, 15, "PROMMI_W_SMA.ani"},
    {1, 37, "ARBEITSLOS_KOCH_W_SMA.ani"}, {1, 39, "ARBEITSLOS_SERVICE_W_SMA.ani"}, {1, 38, "ARBEITSLOS_MANAGER_W_SMA.ani"},
};
constexpr PersonFile kInRooms[] = {
    {0, 0, "KID_M_BIG.ani"}, {0, 1, "TEEN_M_BIG.ani"}, {0, 2, "STUDENT_M_BIG.ani"}, {0, 3, "PROLL_M_BIG.ani"}, {0, 4, "BUERO_M_BIG.ani"},
    {0, 5, "BONZE_M_BIG.ani"}, {0, 6, "GRUFTIE_M_BIG.ani"}, {0, 7, "TOURISTEN_M_BIG.ani"}, {0, 19, "SERVICE_M_BIG.ani"}, {0, 17, "KOCH_M_BIG.ani"},
    {0, 24, "BUERGERMEISTER_M_BIG.ani"}, {0, 20, "LAUFBURSCHE_M_BIG.ani"}, {0, 22, "PUNK_M_BIG.ani"}, {0, 18, "MANAGER_M_BIG.ani"},
    {0, 26, "RATTE.ani"}, {0, 27, "KAKERLAKE.ani"}, {0, 28, "WURM.ani"}, {0, 31, "KURRIER_M_BIG.ani"}, {0, 30, "SCHLAEGER_M_BIG.ani"},
    {0, 29, "DARKMAN_BIG.ani"}, {0, 13, "POLIZIST_BIG.ani"}, {0, 10, "BEAMTER_M_BIG.ani"}, {0, 11, "FATMAN_M_BIG.ani"},
    {0, 32, "KAMMERJAEGER_M_BIG.ani"}, {0, 14, "REINIGUNG_M_BIG.ani"}, {0, 23, "WACHE_M_BIG.ani"}, {0, 15, "PROMMI_M_BIG.ani"},
    {0, 33, "WISSENSCHAFTLER_M_BIG.ani"}, {1, 0, "KID_W_BIG.ani"}, {1, 1, "TEEN_W_BIG.ani"}, {1, 2, "STUDENT_W_BIG.ani"}, {1, 3, "PROLL_W_BIG.ani"},
    {1, 4, "BUERO_W_BIG.ani"}, {1, 5, "BONZE_W_BIG.ani"}, {1, 6, "GRUFTIE_W_BIG.ani"}, {1, 7, "TOURISTEN_W_BIG.ani"}, {1, 19, "SERVICE_W_BIG.ani"},
    {1, 17, "KOCH_W_BIG.ani"}, {1, 18, "MANAGER_W_BIG.ani"}, {1, 15, "PROMMI_W_BIG.ani"}, {1, 20, "LAUFBURSCHE_M_BIG.ani"},
};
// The cars, in the order of their numbers. All variants of a body, A and the following letters, have the same lights.
struct Body { const char* name; int32_t variants; };
constexpr Body kBodies[] = {
    {"KLEINWAG01", 6}, {"KLEINWAG02", 6}, {"LIMUSINE01", 6}, {"LIMUSINE02", 6}, {"LKW01", 1}, {"MITTELKLASSE01", 6}, {"MITTELKLASSE02", 6}, {"POLIZEI01", 1},
    {"VAN01", 6},
};
} // namespace

void SpriteLibrary::create(Archives& archives) {
    Surface& display = drawing_ports().display_surface();
    const auto load_sprite = [&](const char* file) { return new_sprite(display, archives, file); };
    const auto load_set = [&](const std::string& file) { return new_animations(display, archives, file.c_str()); };

    maps().create(0);
    container() = address_of(&archives);
    detail() = 0xff;
    view() = target() = nullptr;
    view_buffer() = nullptr;
    target_x() = target_y() = 0;
    drawing_ports().changed_area() = nullptr;
    palettes() = nullptr;
    sprite_count() = 0;
    for (int32_t colour = 0; colour < DrawingPorts::kRangeColours; ++colour) for (const bool outer : {false, true}) {
        char file[16];
        std::snprintf(file, sizeof file, outer ? "ping_%02d.spr" : "pink_%02d.spr", colour);
        drawing_ports().range_dots(outer)[colour] = load_sprite(file);
    }
    drawing_ports().person_shadow() = load_sprite("man_shadow.spr");
    for (int32_t i = 0; i < kRoom; ++i) {
        LibrarySprite& entry = sprites()[i];
        entry.layer = 0xff;
        entry.name[0] = '\0';
        entry.sprite = entry.lights = entry.shadow = entry.glow = nullptr;
        entry.animations = nullptr;
    }
    std::iota(renumbered(), renumbered() + kRoom, uint16_t(0));
    city_nothing() = city_taken() = room_nothing() = room_taken() = nullptr;
    // All sets, from people() to plane_shield(). The original clears two pointers too many and so takes the class away from the list of maps,
    // which does no harm: nobody calls a virtual function of it.
    std::memset(static_cast<void*>(&people(0, 0)), 0, reinterpret_cast<std::byte*>(&maps().ids) - reinterpret_cast<std::byte*>(&people(0, 0)));

    for (const PersonFile& p : kInTheStreet) people(p.sex, p.look) = load_set(p.name);
    for (const PersonFile& p : kInRooms) special_people(p.sex, p.look) = load_set(p.name);
    car(0) = load_set("ALBERTO01_00.ani");
    car_lights(0) = load_set("ALBERTO01.M.ani");
    int32_t model = 1;
    for (const Body& b : kBodies)
        for (int32_t variant = 0; variant < b.variants; ++variant, ++model) {
            car(model) = load_set(std::string(b.name) + char('A' + variant) + "_00.ani");
            car_lights(model) = variant ? car_lights(model - variant) : load_set(std::string(b.name) + ".M.ani");
        }
    devil() = load_set("TEUFEL.ani");
    angel() = load_set("ENGEL.ani");
    graffiti() = load_set("GRAFFITI.ani");
    stink_bomb() = load_set("STINKBOMBE.ani");
    signs() = load_set("KOPFICON.ani");
    dirt() = load_set("TPIZZA.ani");
    bomb() = load_set("BOMBE.ani");
    explosion() = load_set("EXPLO.ani");
    planes() = load_set("ZEP01A_00.ani");
    for (int32_t side = 0; side < kSides; ++side) plane_label(side) = load_set("ZEP_WLOGO_0" + std::to_string(side + 1) + ".ani");
    for (int32_t side = 0; side < kSides; ++side) plane_shield(side) = load_set("ZEP_WSCHILD_0" + std::to_string(side + 1) + ".ani");

    // The files of what is written on a plane count from its corner.
    constexpr Point kOnPlane[kSides] = {{108, 171}, {86, 171}, {107, 170}, {86, 171}};
    for (int32_t side = 0; side < kSides; ++side)
        for (AnimationSet* const s : {plane_label(side).get(), plane_shield(side).get()}) {
            s->sequences()[0].offset_x -= kOnPlane[side].x;
            s->sequences()[0].offset_y -= kOnPlane[side].y;
        }
    constexpr int32_t kAnyPlace = -1;
    dirt_animation() = dirt()->add(kAnyPlace);
    building_signs() = signs()->add(kAnyPlace);
    for (int32_t company = 0; company < kCompanyCount; ++company) {
        company_planes()[company] = planes()->add(kAnyPlace);
        for (int32_t side = 0; side < kSides; ++side) plane_shield_animation(company, side) = plane_shield(side)->add(kAnyPlace);
        for (int32_t side = 0; side < kSides; ++side) plane_label_animation(company, side) = plane_label(side)->add(kAnyPlace);
    }
    for (int32_t distance = 0; distance < kCircleRadius; ++distance)
        circle_widths()[distance] = whole(2 * std::sqrt(double(kCircleRadius * kCircleRadius - distance * distance)));
}
} // namespace pc2::sim
