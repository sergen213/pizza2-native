// People in saved games. The order of the fields is the file format.
#include <array>
#include "sim/host.h"
#include "sim/map_ports.h"
#include "sim/people_internal.h"

namespace pc2::sim {
namespace {
// The fields before the figure.
auto fields_in_file(Person& p) {
    return std::to_array<SavedField>({
        saved(p.name(), Person::kNameBytes), saved(p.look()), saved(p.city()), saved(p.role()), saved(p.guest_group()), saved(p.state()), saved(p.time_zone()),
        saved(p.bubble()), saved(p.countdown()), saved(p.countdown_start()), saved(p.searching()), saved(p.employee()), saved(p.found()), saved(p.squad()),
        saved(&p.opinion(0), Person::kCompanies), saved(p.inside()), saved(p.next_role()), saved(p.until_slot()), saved(p.off_duty()), saved(p.sent_away()),
        saved(p.facing()), saved(p.goal()), saved(p.target()), saved(p.errand()), saved(p.partner()), saved(p.pause()), saved(p.counter()), saved(p.verdict()),
        saved(&p.visits(0), Person::kCompanies), saved(p.has_plan()), saved(p.job()), saved(p.health()), saved(p.hired_by()), saved(p.hidden()),
        saved(p.condition()), saved(&p.last_rating(0), Person::kCompanies), saved(p.expected_rating()),
    });
}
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
    for (const SavedField& f : fields_in_file(*this)) out.write(f.at, f.bytes);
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
    for (const SavedField& f : fields_in_file(*this)) in.read(f.at, f.bytes);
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
