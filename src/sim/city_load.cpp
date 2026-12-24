#include <cstring>
#include "sim/city.h"
#include "sim/city_ports.h"
#include "sim/game.h"
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/new_list.h"

namespace pc2::sim {
// The lists of buildings and applicants exist and are empty. The order is that of the file.
void City::load(Reader& r) {
    const auto get = [&](size_t offset, uint32_t bytes) { r.read(&field<uint8_t>(offset), bytes); };
    auto number = r.get<int32_t>();
    const List& maps = map_ports().library().maps();
    maps.to_position(number);
    map() = maps.at<Map>(number);
    get(0xc1c, 4);
    get(0x04, 32);
    get(0x44, 4);
    get(0xc20, 24);
    const auto bytes = r.get<uint32_t>();
    if (bytes != kFileBytes) std::memset(&field<uint8_t>(0x04), 0, kFileBytes); // an older version, with less
    get(0x04, bytes);
    struct Part { uint16_t offset, bytes; };
    for (const Part p : {Part{0xdac, 24}, {0xdc4, 4}, {0xdc8, 0x1e0}, {0xc38, 0x60}, {0xc98, 24}, {0xcc8, 24}, {0xd40, 24}, {0xd58, 48}, {0xd88, 36}, {0xce0, 0x60},
                         {0xcb0, 24}, {0xfe4, 0xc0}, {0x10ac, 4}, {0x10b0, 4}, {0x10b4, 4}, {0x10b8, 4}, {0x10c4, 4}, {0x10d0, 0x78}, {0x10c0, 4}, {0x10bc, 4},
                         {0x10cc, 4}, {0x10c8, 4}, {0x1148, 4}, {0x114c, 4}, {0x1150, 4}, {0x1154, 4}}) get(p.offset, p.bytes);
    for (int32_t left = r.get<int32_t>(); left > 0; --left) {
        auto& b = *static_cast<Building*>(host().allocate(Building::kBytes));
        b.load(r);
        buildings().add(&b);
    }
    const auto looking = r.get<int32_t>();
    if (looking < 0 || looking > kMostSavedEntries) return r.fail();
    for (int32_t i = 0; i < looking; ++i) {
        const auto place = r.get<int32_t>(), file = r.get<int32_t>();
        auto* const a = static_cast<Applicant*>(host().allocate(sizeof(Applicant)));
        *a = {game().staff().at<Employee>(file), place};
        applicants().add(a);
    }
    get(0x10a4, 4);
    find_stations();
    city_ports().load_small_picture(*this);
}
void City::find_stations() {
    const WorkList stations(buildings_of(BuildingType::UndergroundStation, nullptr, false));
    for (int32_t i = 0; i < stations->count; ++i)
        if (Node* const n = map()->node(Graph::Footpaths, stations->at<Building>(i)->door()); n && n->kind == Node::kStation) map()->stations().add(n);
    stations->clear();
}
} // namespace pc2::sim
