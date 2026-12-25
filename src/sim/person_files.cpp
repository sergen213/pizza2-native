// People in saved games. The order of the fields is the file format.
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
struct Part { uint16_t offset, bytes; };
// The fields before the figure, which are written as they are.
constexpr Part kParts[] = {
    {0x04, 0x20}, {0x24, 4}, {0x28, 4}, {0x30, 4}, {0x34, 4}, {0x38, 4}, {0x3c, 4}, {0x40, 2}, {0x44, 4}, {0x48, 4}, {0x4c, 4}, {0x50, 4}, {0x54, 4},
    {0x58, 4}, {0x5c, 0x18}, {0x74, 4}, {0x78, 4}, {0x7c, 4}, {0x80, 1}, {0x81, 1}, {0x84, 4}, {0x88, 4}, {0x8c, 4}, {0x90, 4}, {0x10c, 4}, {0x94, 4},
    {0x98, 4}, {0x9c, 4}, {0x14c, 0x18}, {0xa0, 4}, {0xa4, 4}, {0xa8, 4}, {0x110, 4}, {0x104, 1}, {0x108, 4}, {0xac, 0x18}, {0x2c, 4},
};
List& maps() { return map_ports().library().maps(); }
int32_t number_of(City& c, Building* b) { return c.buildings().id_of(address_of(b)); }

// Something that may be missing: 1 and the thing, or 0.
void save_building(Writer& out, City& c, Building* b) {
    out.put(b ? 1 : 0);
    if (b) out.put(number_of(c, b));
}
Building* load_building(Reader& in, City& c) { return in.get<int32_t>() ? c.buildings().at<Building>(in.get<int32_t>()) : nullptr; }
} // namespace

void Person::save(Writer& out) {
    City& c = *game().city(city());
    for (const Part& p : kParts) out.write(&field<uint8_t>(p.offset), p.bytes);
    out.put(maps().id_of(address_of(map().get())));
    out.put(figure() ? 1 : 0);
    if (figure()) map()->save_figure(out, *figure());
    save_building(out, c, home().get());
    save_building(out, c, building().get());
    save_building(out, c, assignment().get());
    save_building(out, c, aim().get());
    for (int zone = 0; zone < kTimeZones; ++zone) save_building(out, c, plan(zone).get());
    save_building(out, c, pizzeria().get());
    out.put(destination() ? 1 : 0);
    if (destination()) out.put(destination()->id);
    out.put(orders().count);
    for (int i = 0; i < orders().count; ++i) out.put(orders().find(i));
    out.put(seen().count);
    for (int i = 0; i < seen().count; ++i) out.put(number_of(c, seen().at<Building>(i)));
}
// The lists exist and are empty.
void Person::load(Reader& in) {
    for (const Part& p : kParts) in.read(&field<uint8_t>(p.offset), p.bytes);
    map() = maps().at<Map>(in.get<int32_t>());
    const Profession job = is(Role::JobSeeker) ? game().staff().at<Employee>(employee())->profession() : Profession::Any;
    this->create_figure(inside(), this->role(), job);
    if (in.get<int32_t>() == 1) map()->load_figure(in, *figure());
    else figure() = nullptr;                                    // the new one is lost, as in the original
    City& c = *game().city(city());
    home() = load_building(in, c);
    building() = load_building(in, c);
    assignment() = load_building(in, c);
    aim() = load_building(in, c);
    for (int zone = 0; zone < kTimeZones; ++zone) plan(zone) = load_building(in, c);
    pizzeria() = load_building(in, c);
    destination() = nullptr;
    if (in.get<int32_t>())
        if (const auto id = in.get<uint16_t>(); map()) destination() = map()->node_with_id(Graph::Footpaths, id);
    for (int left = in.get<int32_t>(); left > 0; --left) orders().add(in.get<uint32_t>());
    for (int left = in.get<int32_t>(); left > 0; --left) seen().add(c.buildings().at<Building>(in.get<int32_t>()));
}
} // namespace pc2::sim
